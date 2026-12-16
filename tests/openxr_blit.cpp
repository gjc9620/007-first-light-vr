// SPDX-License-Identifier: GPL-3.0-or-later
#include "openxr/blit.hpp"
#include "openxr/menu_cursor.hpp"
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <DirectXPackedVector.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <span>
#include <string_view>
#include <system_error>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace flvr::oxr;
namespace {
using Color=std::array<float,4>;
using Point=std::array<unsigned,2>;
constexpr auto fp16=DXGI_FORMAT_R16G16B16A16_FLOAT;
void require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
void check(HRESULT hr,const char* what){if(FAILED(hr))throw std::system_error(static_cast<int>(hr),std::system_category(),what);}
void transition(ID3D12GraphicsCommandList* list,ID3D12Resource* r,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) {
    if(before==after)return;
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={r,0,before,after};list->ResourceBarrier(1,&b);
}

struct Fixture {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12DescriptorHeap> heap;
    unsigned descriptorCount{};
    uint64_t serial{};
    explicit Fixture(bool hardware){
        ComPtr<IDXGIFactory6> factory;check(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)),"DXGI factory");
        ComPtr<IDXGIAdapter1> adapter;
        if(!hardware)check(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)),"WARP adapter");
        else {
            for(UINT i=0;;i++) {
                auto hr=factory->EnumAdapterByGpuPreference(i,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,IID_PPV_ARGS(&adapter));
                check(hr,"Enumerate hardware graphics adapter");
                DXGI_ADAPTER_DESC1 ad{};check(adapter->GetDesc1(&ad),"Hardware adapter description");
                if(!(ad.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)&&SUCCEEDED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,__uuidof(ID3D12Device),nullptr)))break;
                adapter.Reset();
            }
        }
        DXGI_ADAPTER_DESC1 ad{};check(adapter->GetDesc1(&ad),"Adapter description");
        require(bool(ad.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)!=hardware,"Incorrect adapter class");
        check(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)),"D3D12 device");
        auto id=device->GetAdapterLuid();require(id.HighPart==ad.AdapterLuid.HighPart&&id.LowPart==ad.AdapterLuid.LowPart,"Wrong adapter LUID");
        std::wcout<<L"Adapter: "<<ad.Description<<L"\n";
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"DIRECT queue");
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"Test fence");
        check(device->CreateCommandAllocator(q.Type,IID_PPV_ARGS(&alloc)),"Test allocator");
        check(device->CreateCommandList(0,q.Type,alloc.Get(),nullptr,IID_PPV_ARGS(&list)),"Test list");
        check(list->Close(),"Close initial list");
        D3D12_DESCRIPTOR_HEAP_DESC h{D3D12_DESCRIPTOR_HEAP_TYPE_RTV,32,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
        check(device->CreateDescriptorHeap(&h,IID_PPV_ARGS(&heap)),"Test RTV heap");
    }
    void begin(){check(alloc->Reset(),"Reset test allocator");check(list->Reset(alloc.Get(),nullptr),"Reset test list");}
    void finish() {
        check(list->Close(),"Close test list");
        ID3D12CommandList* cmd=list.Get();queue->ExecuteCommandLists(1,&cmd);
        check(queue->Signal(fence.Get(),++serial),"Signal test list");
        check(fence->SetEventOnCompletion(serial,nullptr),"Wait for test queue");
        check(device->GetDeviceRemovedReason(),"Test device health");
    }
    ComPtr<ID3D12Resource> texture(unsigned w,unsigned h,DXGI_FORMAT format) {
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width=w;d.Height=h;d.MipLevels=d.DepthOrArraySize=1;d.SampleDesc.Count=1;
        d.Format=format;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        ComPtr<ID3D12Resource> result;
        check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&result)),"Create test color texture");
        return result;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE view(ID3D12Resource* r,DXGI_FORMAT f) {
        require(descriptorCount<32,"Test RTV heap full");
        auto handle=heap->GetCPUDescriptorHandleForHeapStart();handle.ptr+=descriptorCount++*device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        D3D12_RENDER_TARGET_VIEW_DESC d{};d.Format=f;d.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(r,&d,handle);return handle;
    }
    void patch(D3D12_CPU_DESCRIPTOR_HANDLE view,Point p,const Color& value) {
        const D3D12_RECT rect{LONG(p[0]),LONG(p[1]),LONG(p[0]+1),LONG(p[1]+1)};
        list->ClearRenderTargetView(view,value.data(),1,&rect);
    }
    std::vector<Color> pixels(ID3D12Resource* image,DXGI_FORMAT viewFormat,std::span<const Point> points) {
        const bool half=viewFormat==fp16;
        const bool bgra=viewFormat==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width=points.size()*512;d.Height=d.MipLevels=d.DepthOrArraySize=d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_READBACK;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        ComPtr<ID3D12Resource> buf;
        check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&buf)),"Create sample readback");
        begin();transition(list.Get(),image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION from{};from.pResource=image;from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        for(size_t i=0;i<points.size();i++) {
            D3D12_TEXTURE_COPY_LOCATION to{};to.pResource=buf.Get();to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            to.PlacedFootprint.Offset=i*512;to.PlacedFootprint.Footprint={viewFormat,1,1,1,256};
            const auto [x,y]=points[i];D3D12_BOX box{x,y,0,x+1,y+1,1};list->CopyTextureRegion(&to,0,0,0,&from,&box);
        }
        transition(list.Get(),image,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);finish();
        std::vector<Color> out(points.size());void* mapped{};D3D12_RANGE range{0,SIZE_T(d.Width)};
        check(buf->Map(0,&range,&mapped),"Read sampled pixels");
        for(size_t i=0;i<points.size();i++) {
            auto bytes=static_cast<uint8_t*>(mapped)+i*512;
            for(unsigned c=0;c<4;c++) {
                if(half){uint16_t bits{};std::memcpy(&bits,bytes+2*c,2);out[i][c]=DirectX::PackedVector::XMConvertHalfToFloat(bits);}
                else out[i][c]=bytes[bgra&&c<3?2-c:c]/255.f;
            }
        }
        D3D12_RANGE none{};buf->Unmap(0,&none);return out;
    }
};
Color pattern(unsigned eye,unsigned x,unsigned y) {
    return {float((x+3*eye)%8)/8.f,float((y+eye)%8)/8.f,float((x+y+4*eye)%8)/8.f,eye?0.5f:0.75f};
}
float encode(float x){return x<=0.0031308f?x*12.92f:1.055f*std::pow(x,1/2.4f)-0.055f;}
float decode(float x){return x<=0.04045f?x/12.92f:std::pow((x+0.055f)/1.055f,2.4f);}
void matches(Color got,Color expected,float eps) {
    for(unsigned c=0;c<4;c++) {
        if(!(std::abs(got[c]-expected[c])<=eps)) {
            std::cerr<<"channel "<<c<<" expected "<<expected[c]<<" got "<<got[c]<<"\n";
            throw std::runtime_error("OpenXR color mismatch");
        }
    }
}
void softwareRegression(Fixture& f,Blitter& blit) {
    std::array<ComPtr<ID3D12Resource>,2> eyes{f.texture(8,8,fp16),f.texture(8,8,fp16)};
    std::array<ComPtr<ID3D12Resource>,2> targets{f.texture(4,3,DXGI_FORMAT_R16G16B16A16_TYPELESS),f.texture(4,3,DXGI_FORMAT_B8G8R8A8_TYPELESS)};
    f.begin();
    for(unsigned eye=0;eye<2;eye++) {
        const auto view=f.view(eyes[eye].Get(),fp16);
        for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++)f.patch(view,{x,y},pattern(eye,x,y));
        transition(f.list.Get(),eyes[eye].Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    f.finish();
    auto leftOther=f.texture(4,3,fp16),rightOther=f.texture(4,3,DXGI_FORMAT_B8G8R8A8_TYPELESS);
    const auto rightFormat=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    const std::array leftChain{leftOther.Get(),targets[0].Get()};
    const std::array rightChain{targets[1].Get(),rightOther.Get()};
    auto left=blit.prepare_targets(leftChain,fp16);
    auto right=blit.prepare_targets(rightChain,rightFormat);
    require(left.at(1).resource()==targets[0].Get()&&right.at(0).resource()==targets[1].Get(),
            "Independent swapchain indices were not preserved");
    const std::array pair{Blit{eyes[0].Get(),targets[0].Get(),fp16,.125f,.25f,.625f,.625f,false,&left.at(1)},
                          Blit{eyes[1].Get(),targets[1].Get(),rightFormat,.375f,.125f,.875f,.5f,false,&right.at(0)}};
    bool badFormat=false;
    try{blit.prepare_targets(std::array{leftOther.Get(),rightOther.Get()},fp16);}
    catch(const std::invalid_argument&){badFormat=true;}
    require(badFormat,"Partial initialization accepted an incompatible image");
    ComPtr<ID3D12Fence> gate;check(f.device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gate)),"Busy test gate");
    check(f.queue->Wait(gate.Get(),1),"Queue test gate");
    bool busy=false;
    try {
        for(unsigned i=0;i<3;i++)blit.render(pair);
        try{blit.render(pair);}catch(const BlitBusy&){busy=true;}
    }catch(...){gate->Signal(1);throw;}
    check(gate->Signal(1),"Open test gate");
    require(busy,"Three in-flight slots must drop the fourth submission");
    blit.drain();
    // An invalid frame must not put a GPU wait on the shared presentation
    // queue. A valid one must still wait for the producer before sampling.
    auto rejectedPoint=[&](ProducerPoint p) {
        try{blit.render(pair,p);}catch(const std::invalid_argument&){return true;}
        return false;
    };
    auto event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    require(event!=nullptr,"Producer test event");
    try {
        require(rejectedPoint({nullptr,2})&&rejectedPoint({gate.Get(),0})&&
                rejectedPoint({gate.Get(),UINT64_MAX}),"Incomplete producer point accepted");
        auto invalid=pair;
        invalid[1].target=invalid[0].target;
        bool refused=false;
        try{blit.render(invalid,{gate.Get(),2});}catch(const std::invalid_argument&){refused=true;}
        require(refused,"Invalid targets reached producer wait");
        auto cachedMismatch=pair;
        cachedMismatch[0].prepared=&left[0];
        refused=false;
        try{blit.render(cachedMismatch,{gate.Get(),2});}catch(const std::invalid_argument&){refused=true;}
        require(refused,"Wrong cached image reached producer wait");
        cachedMismatch=pair;cachedMismatch[1].targetFormat=fp16;
        refused=false;
        try{blit.render(cachedMismatch,{gate.Get(),2});}catch(const std::invalid_argument&){refused=true;}
        require(refused,"Wrong cached view format reached producer wait");
        auto mark=[&](DWORD timeout) {
            check(f.queue->Signal(f.fence.Get(),++f.serial),"Signal progress marker");
            check(f.fence->SetEventOnCompletion(f.serial,event),"Watch progress marker");
            return WaitForSingleObject(event,timeout);
        };
        require(mark(2000)==WAIT_OBJECT_0,"Rejected frame blocked unrelated queue work");
        blit.render(pair,{gate.Get(),2});
        require(mark(35)==WAIT_TIMEOUT&&f.fence->GetCompletedValue()<f.serial,
                "Blit finished before producer");
        check(gate->Signal(2),"Release producer");
        require(WaitForSingleObject(event,2000)==WAIT_OBJECT_0,"Producer handoff did not recover");
    } catch(...) {
        gate->Signal(2);
        CloseHandle(event);
        throw;
    }
    CloseHandle(event);
    blit.drain();
    std::vector<Point> points;for(unsigned y=0;y<3;y++)for(unsigned x=0;x<4;x++)points.push_back({x,y});
    for(unsigned eye=0;eye<2;eye++) {
        auto px=f.pixels(targets[eye].Get(),pair[eye].targetFormat,points);
        for(size_t i=0;i<points.size();i++){
            const auto [x,y]=points[i];auto expected=pattern(eye,x+(eye?3:1),y+(eye?1:2));
            if(eye)for(unsigned c=0;c<3;c++)expected[c]=encode(expected[c]);
            matches(px[i],expected,eye?1.1f/255.f:.0001f);
        }
    }
    const auto menu=f.texture(2,1,DXGI_FORMAT_B8G8R8A8_UNORM),linear=f.texture(1,1,fp16),srgb=f.texture(1,1,DXGI_FORMAT_R8G8B8A8_TYPELESS);
    const Color a{0,64/255.f,16/255.f,.2f},b{1,192/255.f,16/255.f,.8f};
    f.begin();auto view=f.view(menu.Get(),DXGI_FORMAT_B8G8R8A8_UNORM);f.patch(view,{0,0},a);f.patch(view,{1,0},b);
    transition(f.list.Get(),menu.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);f.finish();
    const auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    auto srgbViews=blit.prepare_targets(std::array{srgb.Get()},rgba);
    const std::array theatre{Blit{menu.Get(),linear.Get(),fp16,0,0,1,1,true},
                             Blit{menu.Get(),srgb.Get(),rgba,0,0,1,1,true,&srgbViews[0]}};
    blit.render(theatre);blit.drain();
    Color expected{};for(unsigned c=0;c<3;c++)expected[c]=(decode(a[c])+decode(b[c]))*.5f;expected[3]=.5f;
    const std::array<Point,1> center{{{0,0}}};
    matches(f.pixels(linear.Get(),fp16,center)[0],expected,.0006f);
    for(unsigned c=0;c<3;c++)expected[c]=encode(expected[c]);
    matches(f.pixels(srgb.Get(),theatre[1].targetFormat,center)[0],expected,1.1f/255.f);
    // Verify both eyes sample the menu independently, with opaque alpha,
    // distinct panel positions and a cleared surround on recycled targets.
    const auto lPanel=f.texture(8,4,fp16),rPanel=f.texture(8,4,fp16);
    constexpr std::array<float,16> lCorners{-1,1,.5f,1, 0,1,.5f,1, -1,-1,.5f,1, 0,-1,.5f,1};
    constexpr std::array<float,16> rCorners{0,1,.5f,1, 1,1,.5f,1, 0,-1,.5f,1, 1,-1,.5f,1};
    const std::array panels{Blit{menu.Get(),lPanel.Get(),fp16,0,0,1,1,true,nullptr,&lCorners},
                            Blit{menu.Get(),rPanel.Get(),fp16,0,0,1,1,true,nullptr,&rCorners}};
    blit.render(panels);blit.drain();
    for(unsigned eye=0;eye<2;++eye){
        const std::array<Point,3> samples{{{eye*4,1},{eye*4+3,2},{(1-eye)*4,1}}};
        auto colors=f.pixels(panels[eye].target,fp16,samples);
        matches(colors[0],{decode(a[0]),decode(a[1]),decode(a[2]),1},.0006f);
        matches(colors[1],{decode(b[0]),decode(b[1]),decode(b[2]),1},.0006f);
        matches(colors[2],{.003f,.004f,.006f,1},.0001f);
    }
    // Test a hidden hardware cursor drawn into the same menu UV in
    // differently positioned left and right eye panels.
    const auto pointer=map_cursor({100,64},384,216,1920,1080);
    const auto cursorL=f.texture(768,216,fp16),cursorR=f.texture(768,216,fp16);
    std::array withCursor{Blit{menu.Get(),cursorL.Get(),fp16,0,0,1,1,true,nullptr,&lCorners,pointer},
                          Blit{menu.Get(),cursorR.Get(),fp16,0,0,1,1,true,nullptr,&rCorners,pointer}};
    blit.render(withCursor);blit.drain();
    for(unsigned eye=0;eye<2;++eye) {
        unsigned x=100+384*eye;
        const std::array<Point,3> samples{{{x,64},{x+1,64},{x+3,64}}};
        auto px=f.pixels(withCursor[eye].target,fp16,samples);
        matches(px[0],{1,1,1,1},.0001f);
        matches(px[1],{0,0,0,1},.0001f);
        matches(px[2],{1,1,1,1},.0001f);
    }
    // A white two-pixel stroke on a black SDR subtitle line reaches
    // both stereo images without clearing their unrelated colour.
    {
        const auto ui=f.texture(960,540,DXGI_FORMAT_R8G8B8A8_UNORM);
        const auto targetL=f.texture(960,540,fp16),targetR=f.texture(960,540,fp16);
        f.begin();auto uiView=f.view(ui.Get(),DXGI_FORMAT_R8G8B8A8_UNORM);
        constexpr Color black{0,0,0,1},white{1,1,1,1};
        f.list->ClearRenderTargetView(uiView,black.data(),0,nullptr);
        f.patch(uiView,{480,461},white);
        f.patch(uiView,{481,461},white);
        transition(f.list.Get(),ui.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COMMON);
        f.finish();
        constexpr std::array<float,16> full{-1,1,.5f,1,1,1,.5f,1,-1,-1,.5f,1,1,-1,.5f,1};
        const std::array draws{Blit{eyes[0].Get(),targetL.Get(),fp16,0,0,1,1,false},
            Blit{eyes[1].Get(),targetR.Get(),fp16,0,0,1,1,false},
            Blit{ui.Get(),targetL.Get(),fp16,0,0,1,1,true,nullptr,&full,{},true},
            Blit{ui.Get(),targetR.Get(),fp16,0,0,1,1,true,nullptr,&full,{},true}};
        const std::array<Point,2> coords{{{480,461},{480,270}}};
        blit.render({draws.data(),2});blit.drain();
        const auto a=f.pixels(targetL.Get(),fp16,coords)[1],b=f.pixels(targetR.Get(),fp16,coords)[1];
        blit.render(draws);blit.drain();
        for(unsigned i=0;i<2;++i){
            auto result=f.pixels(draws[i].target,fp16,coords);
            require(result[0][0]>.98f&&result[0][1]>.98f,"Subtitle missed an eye");
            matches(result[1],i?b:a,.001f);
        }
    }
    for(auto& draw:withCursor)draw.cursor={};
    blit.render(withCursor);blit.drain();
    require(f.pixels(cursorL.Get(),fp16,std::array<Point,1>{{{100,64}}})[0][0]<.1f,
            "Previous cursor retained after hiding");
    auto bad=pair;bad[1].target=bad[0].target;
    bool rejected=false;try{blit.render(bad);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Aliased targets must be rejected");blit.render(pair);blit.drain();
    // Select the other image in each chain, drop both tables while GPU work
    // is pending, then check the selected pixels after safe retirement.
    auto rotated=pair;
    rotated[0].target=leftOther.Get();rotated[0].prepared=&left[0];
    rotated[1].target=rightOther.Get();rotated[1].prepared=&right[1];
    try{
        blit.render(rotated,{gate.Get(),3});
        left.clear();right.clear();
    }catch(...){gate->Signal(3);throw;}
    check(gate->Signal(3),"Release rotated images");blit.drain();
    for(unsigned eye=0;eye<2;++eye){
        auto got=f.pixels(rotated[eye].target,rotated[eye].targetFormat,points);
        auto prior=f.pixels(targets[eye].Get(),pair[eye].targetFormat,points);
        require(got==prior,"Rotated target differs from the first acquired index");
    }
    // A new menu chain reuses index zero with new dimensions and a new RTV.
    auto replacement=f.texture(1,1,fp16);
    auto resized=blit.prepare_targets(std::array{replacement.Get()},fp16);
    Blit newMenu{menu.Get(),replacement.Get(),fp16,0,0,1,1,true,&resized[0]};
    blit.render({&newMenu,1});blit.drain();
    matches(f.pixels(replacement.Get(),fp16,center)[0],f.pixels(linear.Get(),fp16,center)[0],0);
    std::cout<<"WARP: independent UV crops and image indices, rotated/resized targets, FP16, sRGB, in-flight ownership, three slots and rejection/recovery passed.\n";
}
void dreamAir(Fixture& f,Blitter& blit) {
    constexpr unsigned w=3840,h=3552;
    const std::array<Point,5> sample{{{0,0},{w-1,0},{0,h-1},{w-1,h-1},{w/2,h/2}}};
    std::array<ComPtr<ID3D12Resource>,2> eyes{f.texture(w,h,fp16),f.texture(w,h,fp16)};
    std::array<ComPtr<ID3D12Resource>,2> targets{f.texture(w,h,fp16),f.texture(w,h,DXGI_FORMAT_R8G8B8A8_TYPELESS)};
    std::array<std::array<Color,5>,2> colors{};
    f.begin();
    for(unsigned eye=0;eye<2;eye++) {
        auto v=f.view(eyes[eye].Get(),fp16);const Color base=eye?Color{.25f,.5f,.75f,1}:Color{.75f,.25f,.5f,1};
        f.list->ClearRenderTargetView(v,base.data(),0,nullptr);
        for(unsigned i=0;i<sample.size();i++){colors[eye][i]=pattern(eye,i+1,i+3);f.patch(v,sample[i],colors[eye][i]);}
        transition(f.list.Get(),eyes[eye].Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    f.finish();
    const auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    const auto left=blit.prepare_targets(std::array{targets[0].Get()},fp16);
    const auto right=blit.prepare_targets(std::array{targets[1].Get()},rgba);
    const std::array pair{Blit{eyes[0].Get(),targets[0].Get(),fp16,0,0,1,1,false,&left[0]},
                          Blit{eyes[1].Get(),targets[1].Get(),rgba,0,0,1,1,false,&right[0]}};
    blit.render(pair);blit.drain();
    for(unsigned eye=0;eye<2;eye++){auto pixels=f.pixels(targets[eye].Get(),pair[eye].targetFormat,sample);
        for(unsigned i=0;i<sample.size();i++){auto expected=colors[eye][i];if(eye)for(unsigned c=0;c<3;c++)expected[c]=encode(expected[c]);
            matches(pixels[i],expected,eye?1.1f/255.f:.001f);}}
    std::cout<<"Hardware 3840x3552 per eye: independent linear FP16 sources, FP16 and sRGB targets; 4 corners and center per eye passed.\n";
}
}
int main(int argc,char** argv) {
    try {
        const auto a=map_cursor({100,64},384,216,1920,1080);
        const auto b=map_cursor({100,148},384,384,1920,1080,DXGI_SCALING_ASPECT_RATIO_STRETCH);
        require(a.u==b.u&&a.v==b.v&&a.scaleX==1920.f&&a.scaleY==1080.f,"Letterbox cursor offset");
        require(!map_cursor({100,64},384,384,1920,1080,DXGI_SCALING_ASPECT_RATIO_STRETCH).scaleY&&
                !map_cursor({-1,22},384,384,1920,1080).scaleY&&
                !map_cursor({384,22},384,384,1920,1080).scaleY&&
                !map_cursor({100,22},384,384,96,96,DXGI_SCALING_NONE).scaleY,"Cursor outside image");
        CursorActivity activity;
        require(!activity.visible({10,10},false,false,0)&&activity.visible({10,11},false,false,10)&&
                activity.visible({10,11},false,false,500)&&!activity.visible({10,11},false,false,5500)&&
                activity.visible({10,11},false,true,5510)&&activity.visible({10,11},true,false,12000),
                "Hidden cursor movement, idle and click");
        MenuCursor cursor;
        if(GetEnvironmentVariableW(L"FLVR_QA_MENU_CURSOR",nullptr,0)&&
           GetEnvironmentVariableW(L"XR_RUNTIME_JSON",nullptr,0)&&GetEnvironmentVariableW(L"FLVR_MOCK_LOG",nullptr,0)){
            const auto sample=cursor.sample(nullptr,1920,1080);
            require(sample.u==.625f&&sample.v==.375f,"Mock cursor fixture coordinates");
        }
        const bool hardware=argc==2&&std::string_view(argv[1])=="--hardware-dream-air";
        require(hardware||argc==1,"Usage: openxr_blit [--hardware-dream-air]");
        Fixture f(hardware);Blitter blit(f.queue.Get());if(hardware)dreamAir(f,blit);else softwareRegression(f,blit);
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
