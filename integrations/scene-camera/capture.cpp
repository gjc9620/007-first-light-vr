// SPDX-License-Identifier: GPL-3.0-or-later
#include "capture.hpp"
#include "native_queue.hpp"
#include "linear_eye.hpp"
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace flvr::capture {
namespace {
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
void check(HRESULT hr,const char* op) {
    if(FAILED(hr)){std::ostringstream m;m<<op<<" HRESULT 0x"<<std::hex<<static_cast<unsigned long>(hr);throw std::runtime_error(m.str());}
}
struct Eye {ComPtr<ID3D12Resource> buffer; D3D12_PLACED_SUBRESOURCE_FOOTPRINT placed{};UINT64 size{};};
struct Job {
    ComPtr<ID3D12Device> device; ComPtr<ID3D12CommandQueue> queue; ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list; ComPtr<ID3D12Fence> fence; HANDLE event{};
    std::unique_ptr<flvr::PackedEyeConverter> converter; std::unique_ptr<flvr::LinearEyeSlot> slot;
    std::array<Eye,2> eyes; std::array<int,2> sourceLayouts{}; UINT width{},height{}; std::uint64_t update{},qpc{};fs::path folder;
    ~Job(){if(event)CloseHandle(event);}
};
std::future<std::string> ready(std::string value){std::promise<std::string> result;auto f=result.get_future();result.set_value(std::move(value));return f;}
// For a producer which leaves its final color as a copy destination, use the
// engine's exact Direct queue after its waits. The reverse barrier restores
// the tracked layout before the engine can issue the following frame's copies.
void set_copy_destination_readable(Job& j,const std::array<ID3D12Resource*,2>& colors,bool begin) {
    std::array<D3D12_TEXTURE_BARRIER,2> barriers{};
    UINT count{};
    for(unsigned i=0;i<2;++i){
        if(j.sourceLayouts[i]!=D3D12_BARRIER_LAYOUT_COPY_DEST)continue;
        auto& barrier=barriers[count++];
        barrier.pResource=colors[i];
        barrier.SyncBefore=begin?D3D12_BARRIER_SYNC_ALL:D3D12_BARRIER_SYNC_PIXEL_SHADING;
        barrier.SyncAfter=begin?D3D12_BARRIER_SYNC_PIXEL_SHADING:D3D12_BARRIER_SYNC_ALL;
        barrier.AccessBefore=begin?D3D12_BARRIER_ACCESS_COPY_DEST:D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
        barrier.AccessAfter=begin?D3D12_BARRIER_ACCESS_SHADER_RESOURCE:D3D12_BARRIER_ACCESS_COPY_DEST;
        barrier.LayoutBefore=begin?D3D12_BARRIER_LAYOUT_COPY_DEST:D3D12_BARRIER_LAYOUT_SHADER_RESOURCE;
        barrier.LayoutAfter=begin?D3D12_BARRIER_LAYOUT_SHADER_RESOURCE:D3D12_BARRIER_LAYOUT_COPY_DEST;
        barrier.Subresources={0,1,0,1,0,1};
    }
    if(!count)return;
    D3D12_FEATURE_DATA_D3D12_OPTIONS12 capabilities{};
    check(j.device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12,&capabilities,sizeof(capabilities)),"Check enhanced barrier support");
    if(!capabilities.EnhancedBarriersSupported)throw std::runtime_error("Enhanced barriers unavailable for this GPU");
    ComPtr<ID3D12GraphicsCommandList7> list;check(j.list.As(&list),"Get enhanced-barrier command list");
    D3D12_BARRIER_GROUP group{};group.Type=D3D12_BARRIER_TYPE_TEXTURE;group.NumBarriers=count;group.pTextureBarriers=barriers.data();
    list->Barrier(1,&group);
}
void make_readback(Job& j,unsigned i) {
    auto* output=j.slot->output(i);auto desc=output->GetDesc();auto& eye=j.eyes[i];
    j.device->GetCopyableFootprints(&desc,0,1,0,&eye.placed,nullptr,nullptr,&eye.size);
    D3D12_RESOURCE_DESC buf{};buf.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buf.Width=eye.size;buf.Height=buf.DepthOrArraySize=buf.MipLevels=buf.SampleDesc.Count=1;
    buf.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_READBACK;heap.CreationNodeMask=heap.VisibleNodeMask=1;
    check(j.device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buf,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&eye.buffer)),"Create CPU readback");
    D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition={output,0,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE};
    j.list->ResourceBarrier(1,&barrier);
    D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=output;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.pResource=eye.buffer.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=eye.placed;
    j.list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
}
float from_half(std::uint16_t v){
    const int exponent=(v>>10)&31,m=v&1023;
    if(exponent==31)return m?NAN:INFINITY;
    return std::ldexp(float(exponent?1024+m:m),exponent?exponent-25:-24);
}
std::uint8_t preview(float linear){
    if(!std::isfinite(linear))return linear>0?255:0;
    float v=std::max(0.f,linear);v=v/(1.f+v);
    float srgb=v<=0.0031308f?12.92f*v:1.055f*std::pow(v,1.f/2.4f)-.055f;
    return static_cast<std::uint8_t>(std::lround(std::clamp(srgb,0.f,1.f)*255.f));
}
struct Stats {size_t nonzero{},different{};float maxFinite{};};
std::ofstream create(const fs::path& path) {
    std::ofstream stream;stream.exceptions(std::ios::failbit|std::ios::badbit);stream.open(path,std::ios::binary);return stream;
}
void files(Job& j,const fs::path& stage,Stats& leftStats,Stats& rightStats) {
    std::vector<std::uint16_t> left(size_t(j.width)*j.height*4);
    for(unsigned i=0;i<2;++i){
        auto& eye=j.eyes[i]; const auto label=std::string(i?"right":"left");
        auto raw=create(stage/(label+".rgba16f"));auto bmp=create(stage/(label+"-preview.bmp"));
        BITMAPFILEHEADER header{};BITMAPINFOHEADER info{};
        const DWORD pitch=(j.width*3+3)&~3u;
        header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(info);header.bfSize=header.bfOffBits+pitch*j.height;
        info.biSize=sizeof(info);info.biWidth=j.width;info.biHeight=-static_cast<LONG>(j.height);info.biPlanes=1;info.biBitCount=24;info.biSizeImage=pitch*j.height;
        bmp.write(reinterpret_cast<char*>(&header),sizeof(header));bmp.write(reinterpret_cast<char*>(&info),sizeof(info));
        std::vector<unsigned char> rowPreview(pitch);BYTE* mapped{};D3D12_RANGE used{0,static_cast<SIZE_T>(eye.size)};
        check(eye.buffer->Map(0,&used,reinterpret_cast<void**>(&mapped)),"Map GPU-complete readback");
        struct Unmap{ID3D12Resource* r;~Unmap(){D3D12_RANGE none{};r->Unmap(0,&none);}} unmap{eye.buffer.Get()};
        auto& stats=i?rightStats:leftStats;
        for(UINT y=0;y<j.height;++y){
            const auto* row=reinterpret_cast<const std::uint16_t*>(mapped+eye.placed.Offset+size_t(y)*eye.placed.Footprint.RowPitch);
            raw.write(reinterpret_cast<const char*>(row),std::streamsize(j.width)*8);
            for(UINT x=0;x<j.width;++x){
                const auto* v=row+4*x;auto* previous=left.data()+4*(size_t(y)*j.width+x);
                if(!i)std::memcpy(previous,v,8);
                else if(std::memcmp(previous,v,6))++stats.different;
                if(v[0]||v[1]||v[2])++stats.nonzero;
                for(size_t c=0;c<3;++c){
                    const float a=from_half(v[c]);if(std::isfinite(a))stats.maxFinite=std::max(stats.maxFinite,a);
                    rowPreview[x*3+2-c]=preview(a);
                }
            }
            bmp.write(reinterpret_cast<const char*>(rowPreview.data()),pitch);
        }
        raw.close();bmp.close();
    }
}
std::string wait_and_write(std::shared_ptr<Job> j) {
    fs::path staging;
    try{
        // Maintain the GPU allocation lifetime even if the event registration failed.
        while(j->fence->GetCompletedValue()<1){
            if(FAILED(j->device->GetDeviceRemovedReason()))throw std::runtime_error("D3D12 device removed during readback");
            if(j->event)WaitForSingleObject(j->event,80);else Sleep(4);
        }
        check(j->device->GetDeviceRemovedReason(),"GPU completion");
        fs::create_directories(j->folder);
        const auto id="pair-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(j->qpc);
        const auto final=j->folder/id; auto temp=j->folder/(id+".partial");
        if(!fs::create_directory(temp))throw std::runtime_error("Capture staging name is already in use");
        staging=temp; Stats a,b;files(*j,staging,a,b);
        auto metadata=create(staging/"pair.json");
        metadata<<"{\n  \"sourceFormat\": \"R11G11B10_FLOAT\", \"sourceLayouts\": ["<<j->sourceLayouts[0]<<", "<<j->sourceLayouts[1]<<"],\n"
                <<"  \"rawEncoding\": \"RGBA16F little-endian, linear RGB, alpha 1; tightly packed top-down rows\",\n"
                <<"  \"previewEncoding\": \"24-bit BMP, tone map x/(1+x), then sRGB\",\n"
                <<"  \"samplePoint\": \"SDK OnDraw2D inside game Present\", \"requestedGameUpdate\": "<<j->update<<",\n"
                <<"  \"qpcAtRequest\": "<<j->qpc<<", \"width\": "<<j->width<<", \"height\": "<<j->height<<",\n"
                <<"  \"nonzeroRgbPixels\": ["<<a.nonzero<<", "<<b.nonzero<<"], \"highestFiniteChannel\": ["<<a.maxFinite<<", "<<b.maxFinite<<"],\n"
                <<"  \"differentRgbPixels\": "<<b.different<<"\n}\n";
        metadata.close();fs::rename(staging,final);
        return "Saved owned color pair to "+final.string()+"; nonzero RGB pixels "+std::to_string(a.nonzero)+"/"+std::to_string(b.nonzero)+", different "+std::to_string(b.different);
    }catch(const std::exception& e){if(!staging.empty()){std::error_code ec;fs::remove_all(staging,ec);}return std::string("Capture failed: ")+e.what();}
}
}
std::future<std::string> at_present(std::array<ID3D12Resource*,2> colors,std::array<int,2> layouts,
                                    ID3D12CommandQueue* directQueue,std::uint64_t observedUpdate,fs::path folder){
    try{
        const auto eligible=[](int l){return l==D3D12_BARRIER_LAYOUT_SHADER_RESOURCE||l==D3D12_BARRIER_LAYOUT_COPY_DEST;};
        if(!colors[0]||!colors[1]||colors[0]==colors[1]||!directQueue||!observedUpdate||folder.empty()||
           !eligible(layouts[0])||!eligible(layouts[1])||directQueue->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT)
            throw std::runtime_error("Expected a distinct owned pair in a known final color layout and the game Direct queue");
        auto j=std::make_shared<Job>();
        j->sourceLayouts=layouts;
        j->queue=flvr::gpu::native_direct_queue(directQueue);
        directQueue=j->queue.Get();
        j->update=observedUpdate;j->folder=std::move(folder);
        LARGE_INTEGER now{};QueryPerformanceCounter(&now);j->qpc=now.QuadPart;
        check(directQueue->GetDevice(IID_PPV_ARGS(&j->device)),"Read Direct queue device");
        ComPtr<IUnknown> expected;check(j->device.As(&expected),"Get present device identity");
        for(auto* resource:colors){
            ComPtr<ID3D12Device> parent;check(resource->GetDevice(IID_PPV_ARGS(&parent)),"Get color device");
            ComPtr<IUnknown> actual;check(parent.As(&actual),"Get color device identity");
            const auto description=resource->GetDesc();
            if(actual.Get()!=expected.Get()||description.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||
               description.MipLevels!=1||description.DepthOrArraySize!=1||description.SampleDesc.Count!=1||
               description.Format!=DXGI_FORMAT_R11G11B10_FLOAT||(description.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))
                throw std::runtime_error("Eye resource device, format, or single-subresource description changed");
        }
        const auto d=colors[0]->GetDesc();j->width=static_cast<UINT>(d.Width);j->height=d.Height;
        check(j->device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&j->allocator)),"Create capture allocator");
        check(j->device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,j->allocator.Get(),nullptr,IID_PPV_ARGS(&j->list)),"Create capture list");
        j->converter=std::make_unique<flvr::PackedEyeConverter>(j->device.Get());
        j->slot=std::make_unique<flvr::LinearEyeSlot>(j->device.Get());
        set_copy_destination_readable(*j,colors,true);
        j->converter->record(j->list.Get(),*j->slot,colors);
        set_copy_destination_readable(*j,colors,false);
        make_readback(*j,0);make_readback(*j,1);
        check(j->list->Close(),"Close capture list");
        check(j->device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&j->fence)),"Create completion fence");
        j->event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(j->event&&FAILED(j->fence->SetEventOnCompletion(1,j->event))){CloseHandle(j->event);j->event=nullptr;}
        ID3D12CommandList* lists[]{j->list.Get()};directQueue->ExecuteCommandLists(1,lists);
        auto signalled=directQueue->Signal(j->fence.Get(),1);
        if(FAILED(signalled)){
            if(SUCCEEDED(j->device->GetDeviceRemovedReason())&&FAILED(directQueue->Signal(j->fence.Get(),1))){
                // A live queue accepted the list but supplied no completion marker.
                // Retain this one explicitly requested job until process teardown.
                auto* held=new std::shared_ptr<Job>(j);(void)held;
                throw std::runtime_error("Queue completion unavailable; retaining the submitted capture resources");
            }
            check(j->device->GetDeviceRemovedReason(),"Queue removed while signaling capture");
        }
        try{return std::async(std::launch::async,wait_and_write,j);}
        catch(...){return ready(wait_and_write(j));}
    }catch(const std::exception& e){return ready(std::string("Capture failed: ")+e.what());}
}
}
