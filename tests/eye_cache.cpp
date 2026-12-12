// SPDX-License-Identifier: GPL-3.0-or-later
// Two independent software devices, no headset or window required.
#include "linear_eye.hpp"
#include <dxgi1_4.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;
using Resource = ComPtr<ID3D12Resource>;
using Color = std::array<float,4>;
using Pair = std::array<ID3D12Resource*,2>;
constexpr auto readable = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

void check(HRESULT hr,const char* operation) {
    if(FAILED(hr)) throw std::runtime_error(std::string(operation)+" HRESULT "+std::to_string(unsigned(hr)));
}
void require(bool ok,const char* reason) { if(!ok) throw std::runtime_error(reason); }
Resource texture(ID3D12Device* device,UINT width,UINT height,DXGI_FORMAT format=DXGI_FORMAT_R11G11B10_FLOAT) {
    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width=width;desc.Height=height;desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=format;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    Resource result;check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,readable,nullptr,
        IID_PPV_ARGS(&result)),"Make color texture");
    return result;
}
void barrier(ID3D12GraphicsCommandList* list,ID3D12Resource* image,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={image,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};list->ResourceBarrier(1,&b);
}
struct Commands {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    UINT64 serial{};
    explicit Commands(ID3D12Device* d) {
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(d->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"Create DIRECT queue");
        check(d->CreateCommandAllocator(q.Type,IID_PPV_ARGS(&allocator)),"Create allocator");
        check(d->CreateCommandList(0,q.Type,allocator.Get(),nullptr,IID_PPV_ARGS(&list)),"Create list");
        check(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"Create fence");
    }
    void submit() {
        check(list->Close(),"Close list");ID3D12CommandList* lists[]{list.Get()};queue->ExecuteCommandLists(1,lists);
        check(queue->Signal(fence.Get(),++serial),"Signal fence");
        check(fence->SetEventOnCompletion(serial,nullptr),"Wait for fence");
        check(allocator->Reset(),"Reset allocator");check(list->Reset(allocator.Get(),nullptr),"Reset list");
    }
};
void exercise(ID3D12Device* d, ID3D12Device* other) {
    Commands commands(d), foreign(other);
    flvr::PackedEyeConverter converter(d);flvr::LinearEyeSlot slot(d);
    auto a=texture(d,9,7), b=texture(d,9,7), c=texture(d,9,7), x=texture(d,8,5), y=texture(d,8,5);
    auto foreignEye=texture(other,9,7), bad=texture(d,9,7,DXGI_FORMAT_R8G8B8A8_UNORM);
    const Pair ab{a.Get(),b.Get()}, xy{x.Get(),y.Get()};
    D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;heap.NumDescriptors=2;
    ComPtr<ID3D12DescriptorHeap> clearRtvs;
    check(d->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&clearRtvs)),"Create clear views");
    D3D12_HEAP_PROPERTIES readHeap{};readHeap.Type=D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC buf{};buf.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buf.Width=1024;
    buf.Height=buf.DepthOrArraySize=buf.MipLevels=buf.SampleDesc.Count=1;buf.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    Resource readback;check(d->CreateCommittedResource(&readHeap,D3D12_HEAP_FLAG_NONE,&buf,D3D12_RESOURCE_STATE_COPY_DEST,
        nullptr,IID_PPV_ARGS(&readback)),"Make readback");
    const auto verify=[&](const Pair& eyes,const Color& left,const Color& right) {
        auto* list=commands.list.Get();auto rtv=clearRtvs->GetCPUDescriptorHandleForHeapStart();
        const std::array colors{left,right};
        for(UINT i=0;i<2;++i) {
            d->CreateRenderTargetView(eyes[i],nullptr,rtv);
            barrier(list,eyes[i],readable,D3D12_RESOURCE_STATE_RENDER_TARGET);
            list->ClearRenderTargetView(rtv,colors[i].data(),0,nullptr);
            barrier(list,eyes[i],D3D12_RESOURCE_STATE_RENDER_TARGET,readable);
            rtv.ptr+=d->GetDescriptorHandleIncrementSize(heap.Type);
        }
        converter.record(list,slot,eyes);
        for(UINT i=0;i<2;++i) {
            ID3D12Resource* out=slot.output(i);
            auto desc=out->GetDesc(), eyeDesc=eyes[i]->GetDesc();
            require(desc.Width==eyeDesc.Width && desc.Height==eyeDesc.Height,"Wrong output size");
            D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=out;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dst.pResource=readback.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            dst.PlacedFootprint.Offset=512*i;dst.PlacedFootprint.Footprint={DXGI_FORMAT_R16G16B16A16_FLOAT,1,1,1,256};
            D3D12_BOX single{0,0,0,1,1,1};barrier(list,out,readable,D3D12_RESOURCE_STATE_COPY_SOURCE);
            list->CopyTextureRegion(&dst,0,0,0,&src,&single);barrier(list,out,D3D12_RESOURCE_STATE_COPY_SOURCE,readable);
        }
        commands.submit();
        const D3D12_RANGE read{0,520}, noWrite{};void* mem{};
        check(readback->Map(0,&read,&mem),"Read eye results");
        for(UINT i=0;i<2;++i) {
            std::array<uint16_t,4> pixel{};std::memcpy(pixel.data(),static_cast<const BYTE*>(mem)+512*i,sizeof(pixel));
            for(UINT channel=0;channel<4;++channel)
                require(pixel[channel]==(colors[i][channel]?0x3c00:0),"Stale or switched eye pixel");
        }
        readback->Unmap(0,&noWrite);
    };
    const auto rejected=[&](const Pair& eyes,ID3D12GraphicsCommandList* list,ID3D12Resource* gain=nullptr) {
        auto* left=slot.output(0);auto* right=slot.output(1);
        try{converter.record(list,slot,eyes,gain);}catch(const std::invalid_argument&){
            require(left==slot.output(0)&&right==slot.output(1),"Rejected pair changed slot outputs");return;
        }
        throw std::runtime_error("Incompatible input was accepted");
    };
    const Color red{1,0,0,1}, green{0,1,0,1}, blue{0,0,1,1};
    converter.prepare(slot,ab);
    auto* warmLeft=slot.output(0);auto* warmRight=slot.output(1);
    require(warmLeft&&warmRight&&warmLeft!=warmRight,"Missing prewarmed eye outputs");
    for(const auto& invalid:{Pair{nullptr,b.Get()},Pair{b.Get(),b.Get()},Pair{a.Get(),bad.Get()},
                              Pair{a.Get(),x.Get()},Pair{a.Get(),foreignEye.Get()}}){
        bool threw=false;
        try{converter.prepare(slot,invalid);}catch(const std::invalid_argument&){threw=true;}
        require(threw&&slot.output(0)==warmLeft&&slot.output(1)==warmRight,"Invalid theatre pair changed outputs");
    }
    verify(ab,red,green);
    converter.prepare(slot,{b.Get(),a.Get()});
    converter.prepare(slot,{c.Get(),a.Get()});
    require(slot.output(0)==warmLeft&&slot.output(1)==warmRight,"Theatre recreated same-size textures");
    verify(ab,blue,red);verify({c.Get(),b.Get()},green,blue);verify({b.Get(),c.Get()},blue,red);
    for(int attempt=0;attempt<2;++attempt){
        rejected({a.Get(),bad.Get()},commands.list.Get());
        rejected({a.Get(),x.Get()},commands.list.Get());
        rejected({a.Get(),foreignEye.Get()},commands.list.Get());
        rejected({a.Get(),a.Get()},commands.list.Get());
        rejected(xy,commands.list.Get(),bad.Get());
    }
    converter.prepare(slot,xy);
    require(slot.output(0)->GetDesc().Width==8&&slot.output(1)->GetDesc().Height==5,"Theatre resize ignored");
    verify(xy,red,blue);rejected(xy,foreign.list.Get());verify(xy,green,red);verify(ab,green,blue);
    check(d->GetDeviceRemovedReason(),"Primary WARP health");
    check(other->GetDeviceRemovedReason(),"Secondary WARP health");
}

int main() try {
    ComPtr<IDXGIFactory4> factory;check(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)),"Create DXGI factory");
    ComPtr<IDXGIAdapter1> warp;check(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)),"Select WARP");
    DXGI_ADAPTER_DESC1 desc{};check(warp->GetDesc1(&desc),"Identify WARP");
    require((desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)!=0,"Software adapter required");
    ComPtr<ID3D12DeviceFactory> d3d;check(D3D12GetInterface(CLSID_D3D12DeviceFactory,IID_PPV_ARGS(&d3d)),"Get local D3D12 factory");
    d3d->SetFlags(D3D12_DEVICE_FACTORY_FLAG_DISALLOW_STORING_NEW_DEVICE_AS_SINGLETON);
    ComPtr<ID3D12Device> first,second;
    check(d3d->CreateDevice(warp.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&first)),"Create first WARP device");
    check(d3d->CreateDevice(warp.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&second)),"Create second WARP device");
    ComPtr<IUnknown> id1,id2;check(first.As(&id1),"First identity");check(second.As(&id2),"Second identity");
    require(id1.Get()!=id2.Get(),"Two distinct software devices required");exercise(first.Get(),second.Get());
    std::cout<<"Repeated, replaced, swapped and resized eyes produced expected pixels. Invalid pairs, gains and foreign devices were rejected.\n";
    return 0;
} catch(const std::exception& e){ std::cerr<<e.what()<<'\n';return 1; }
