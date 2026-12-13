// SPDX-License-Identifier: GPL-3.0-or-later
// Software WARP, unattached composition swapchains, synthetic source pixels.
#include "../integrations/scene-camera/letterbox_rows.hpp"
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <format>
#include <iostream>
#include <stdexcept>

namespace {
using Microsoft::WRL::ComPtr;
void check(HRESULT hr,const char* why) {
    if(FAILED(hr)) throw std::runtime_error(std::format("{}: 0x{:08X}",why,unsigned(hr)));
}
void require(bool yes,const char* why) {
    if(!yes) throw std::runtime_error(why);
}
bool unavailable(HRESULT hr) { return hr==DXGI_ERROR_NOT_FOUND||hr==DXGI_ERROR_UNSUPPORTED||hr==E_NOTIMPL; }
struct Surface {
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Fence> fence;
    UINT64 timeline{};
    DXGI_SWAP_CHAIN_DESC1 desc{};
    Surface(IDXGIFactory4* factory,ID3D12Device* dev,UINT w,UINT h,DXGI_FORMAT format):device(dev) {
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(dev->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"WARP direct queue");
        check(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"fixture fence");
        desc.Width=w;desc.Height=h;desc.Format=format;desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
        desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;desc.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
        ComPtr<IDXGISwapChain1> first;
        check(factory->CreateSwapChainForComposition(queue.Get(),&desc,nullptr,&first),"unattached swapchain");
        check(first.As(&swap),"swapchain3");
    }
    void drain() {
        check(queue->Signal(fence.Get(),++timeline),"fixture signal");
        check(fence->SetEventOnCompletion(timeline,nullptr),"fixture completion");
        check(device->GetDeviceRemovedReason(),"software device health");
    }
};
std::array<BYTE,4> pattern(unsigned x,unsigned y,unsigned phase) {
    return {BYTE((x*13+y*17+phase)%219),BYTE((x*29+y*3+phase*2)%213),
            BYTE((x*7+y*37+phase*3)%227),255};
}
template<class PixelAt>
void paint_pixels(Surface& s,PixelAt pixelAt) {
    ComPtr<ID3D12Resource> tex,upload;
    check(s.swap->GetBuffer(s.swap->GetCurrentBackBufferIndex(),IID_PPV_ARGS(&tex)),"fixture buffer");
    const auto d=tex->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 size{};
    s.device->GetCopyableFootprints(&d,0,1,0,&fp,nullptr,nullptr,&size);
    D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_UPLOAD;hp.CreationNodeMask=hp.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC b{};b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;b.Width=size;b.Height=1;
    b.MipLevels=b.DepthOrArraySize=b.SampleDesc.Count=1;b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    check(s.device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&b,D3D12_RESOURCE_STATE_GENERIC_READ,
                                             nullptr,IID_PPV_ARGS(&upload)),"fixture upload");
    void* data{};D3D12_RANGE none{};
    check(upload->Map(0,&none,&data),"map fixture upload");
    for(UINT y=0;y<d.Height;++y) for(UINT x=0;x<d.Width;++x) {
        auto pixel=pixelAt(x,y);
        auto* dest=static_cast<BYTE*>(data)+fp.Offset+size_t(y)*fp.Footprint.RowPitch+size_t(x)*4;
        std::copy(pixel.begin(),pixel.end(),dest);
    }
    upload->Unmap(0,nullptr);
    ComPtr<ID3D12CommandAllocator> allocator;ComPtr<ID3D12GraphicsCommandList> list;
    check(s.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)),"fixture allocator");
    check(s.device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list)),"fixture list");
    D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bar.Transition={tex.Get(),0,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_DEST};
    list->ResourceBarrier(1,&bar);
    D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=upload.Get();src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint=fp;dst.pResource=tex.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    std::swap(bar.Transition.StateBefore,bar.Transition.StateAfter);list->ResourceBarrier(1,&bar);
    check(list->Close(),"fixture close");ID3D12CommandList* lists[]{list.Get()};
    s.queue->ExecuteCommandLists(1,lists);s.drain();
}
void paint(Surface& s,unsigned phase) {
    paint_pixels(s,[phase](UINT x,UINT y){return pattern(x,y,phase);});
}
struct Block {
    ComPtr<ID3D12Fence> fence;
    explicit Block(Surface& s) {
        check(s.device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"block fence");
        check(s.queue->Wait(fence.Get(),1),"block software queue");
    }
    ~Block() { if(fence) fence->Signal(1); }
};
void verify(const std::optional<flvr::letterbox::Sample>& sample,const Surface& s,uint64_t serial,
            uint64_t gen,unsigned phase) {
    require(sample&&sample->serial==serial&&sample->generation==gen&&sample->ms==serial+1000&&
            sample->width==s.desc.Width&&sample->height==181,"row capture stamp or dimensions");
    // Independently tabulated for 181 source lines, including the -1 mirror convention.
    constexpr unsigned ys[]{4,14,19,20,22,27,153,158,160,161,166,176};
    for(unsigned r=0;r<12;++r) for(unsigned i=0;i<64;++i) {
        const auto x=static_cast<unsigned>((double(i)+.5)*s.desc.Width/64.);
        const auto c=pattern(x,ys[r],phase);
        if(sample->brightness[r][i]!=std::max({c[0],c[1],c[2]}))
            throw std::runtime_error(std::format("wrong brightness at ({}, {}), serial {}",x,ys[r],serial));
    }
}
void verify_choices(IDXGIFactory4* factory,ID3D12Device* device,DXGI_FORMAT format) {
    Surface s(factory,device,1920,1080,format);
    flvr::letterbox::Reader reader;
    UINT64 serial{};
    auto paint_keys=[&](bool upper,bool lower,bool notch,BYTE green=245) {
        paint_pixels(s,[=](UINT x,UINT y) {
            // Physical source pixels. Neighbouring scanlines are deliberately dark.
            const bool first=upper&&y==795&&x>=911&&x<=936&&!(notch&&x>=922&&x<=925);
            const bool second=lower&&y==825&&x>=949&&x<=970;
            return first||second ? std::array<BYTE,4>{245,green,245,255} : std::array<BYTE,4>{3,3,3,255};
        });
    };
    auto sample=[&](bool aperture,bool expected,const char* why) {
        ++serial;
        require(reader.submit(s.swap.Get(),s.queue.Get(),serial,1,serial+1000,aperture),"submit choice rows");
        s.drain();
        const auto result=reader.poll();
        require(result&&result->serial==serial&&result->aperture.has_value()==aperture&&result->choices==expected,why);
    };
    paint_keys(true,true,true);
    sample(true,true,"valid choice keycaps missed");
    sample(false,false,"choice evidence leaked into a border-only capture");
    paint_keys(true,false,true);
    sample(true,false,"upper key alone reported choices");
    paint_keys(false,true,true);
    sample(true,false,"lower key alone reported choices");
    paint_keys(true,true,false);
    sample(true,false,"solid upper rectangle reported choices");
    paint_keys(true,true,true,30);
    sample(true,false,"saturated colour reported white choice keycaps");
    for(bool withFloor:{false,true}) {
        paint_pixels(s,[=](unsigned x,unsigned y){
            const bool stroke=(y==735||(withFloor&&y==765))&&x>=580&&x<1340&&(x-580)%48<9;
            return stroke ? std::array<BYTE,4>{253,234,239,244} : std::array<BYTE,4>{18,30,94,255};
        });
        for(bool aperture:{true,false}) {
            ++serial;
            require(reader.submit(s.swap.Get(),s.queue.Get(),serial,1,serial+1000,aperture),"submit title rows");
            s.drain();
            const auto result=reader.poll();
            require(result&&result->title==(aperture&&!withFloor)&&!result->choices,
                    "Title sample missed, leaked or confused with repeating scenery");
        }
    }
}
int run() {
    ComPtr<IDXGIFactory4> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI");
    ComPtr<IDXGIAdapter1> warp;auto hr=factory->EnumWarpAdapter(IID_PPV_ARGS(&warp));
    if(unavailable(hr))return 77;
    check(hr,"WARP");
    DXGI_ADAPTER_DESC1 ad{};check(warp->GetDesc1(&ad),"WARP description");
    require((ad.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)!=0,"hardware adapters forbidden");
    ComPtr<ID3D12Device> device;
    hr=D3D12CreateDevice(warp.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device));
    if(unavailable(hr))return 77;
    check(hr,"WARP device");const auto luid=device->GetAdapterLuid();
    require(luid.HighPart==ad.AdapterLuid.HighPart&&luid.LowPart==ad.AdapterLuid.LowPart,"WARP LUID");
    Surface a(factory.Get(),device.Get(),139,181,DXGI_FORMAT_R8G8B8A8_UNORM);
    Surface b(factory.Get(),device.Get(),319,181,DXGI_FORMAT_B8G8R8A8_UNORM);
    flvr::letterbox::Reader reader;
    auto submit=[&](Surface& s,UINT64 n,UINT64 gen) {
        return reader.submit(s.swap.Get(),s.queue.Get(),n,gen,n+1000);
    };
    require(!reader.poll()&&!submit(a,0,1)&&!submit(a,1,0),"invalid stamps accepted");
    paint(a,5);
    {
        Block pause(a);
        require(submit(a,1,1)&&submit(a,2,1)&&submit(a,3,1),"three empty slots");
        require(!reader.poll()&&!submit(a,4,1),"blocked queue or full slots");
    }
    a.drain();
    for(UINT64 n=1;n<=3;++n) verify(reader.poll(),a,n,1,5);
    require(!reader.poll()&&!submit(a,3,1),"replayed sample");
    paint(a,17);
    require(submit(a,4,1),"recycled slot");a.drain();verify(reader.poll(),a,4,1,17);
    paint(b,37);
    {
        Block pause(a);
        require(submit(a,5,1),"old generation");
        require(!submit(b,1,2)&&!reader.poll(),"revoked generation escaped or blocked");
    }
    a.drain();
    require(submit(b,1,2)&&!submit(a,6,1),"new queue or stale generation");
    b.drain();verify(reader.poll(),b,1,2,37);
    // ResizeBuffers also enforces that a drained reader retains no game backbuffer.
    require(submit(b,2,2),"capture before resize");b.drain();
    check(b.swap->ResizeBuffers(2,157,181,b.desc.Format,0),"resize after completed readback");
    b.desc.Width=157;paint(b,81);
    require(submit(b,3,2),"resized surface");b.drain();verify(reader.poll(),b,3,2,81);
    require(!reader.poll(),"unexpected pending sample");
    require(reader.submit(b.swap.Get(),b.queue.Get(),4,2,1004,true),"sample whole primary");
    b.drain();
    auto whole=reader.poll();
    verify(whole,b,4,2,81);
    require(whole->aperture.has_value(),"missing whole primary samples");
    for(unsigned y=0;y<whole->aperture->size();++y){
        for(unsigned x=0;x<whole->aperture->at(y).size();++x){
            const auto color=pattern(unsigned((double(x)+.5)*b.desc.Width/64.),
                                     unsigned((double(y)+.5)*b.desc.Height/36.),81);
            require(whole->aperture->at(y).at(x)==std::max({color[0],color[1],color[2]}),
                    "wrong whole primary sample");
        }
    }
    require(submit(b,5,2),"reuse wide buffer for legacy sample");
    b.drain();
    auto legacy=reader.poll();
    verify(legacy,b,5,2,81);
    require(!legacy->aperture,"old whole primary sample leaked");
    for(auto format:{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM})
        verify_choices(factory.Get(),device.Get(),format);
    std::cout<<"Verified border, aperture, chapter title and dialogue choice samples, two SDR formats, saturated slots, queue change and resize on software WARP.\n";
    return 0;
}
}
int main() {
    try{return run();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
