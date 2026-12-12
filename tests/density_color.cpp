// SPDX-License-Identifier: GPL-3.0-or-later
#include "stereo_exposure.hpp"
#include "linear_eye.hpp"
#include <dxgi1_6.h>
#include <DirectXPackedVector.h>
#include <algorithm>
#include <cmath>
#include "eye_density.hpp"
#include <iostream>
#include <vector>
#include <stdexcept>
#include <string>
using Microsoft::WRL::ComPtr;
using DirectX::PackedVector::XMConvertHalfToFloat;

void ck(HRESULT hr){if(FAILED(hr))throw std::runtime_error("D3D12 HRESULT "+std::to_string(hr));}
void trans(ID3D12GraphicsCommandList* cmd,ID3D12Resource* r,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after){
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;b.Transition={r,0,before,after};cmd->ResourceBarrier(1,&b);
}
ComPtr<ID3D12Resource> buf(ID3D12Device* d,UINT64 n,D3D12_HEAP_TYPE h,D3D12_RESOURCE_STATES state){
    D3D12_HEAP_PROPERTIES mem{};mem.Type=h;mem.CreationNodeMask=mem.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC b{};b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;b.Width=n;b.Height=b.MipLevels=b.DepthOrArraySize=b.SampleDesc.Count=1;b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> out;ck(d->CreateCommittedResource(&mem,D3D12_HEAP_FLAG_NONE,&b,state,nullptr,IID_PPV_ARGS(&out)));return out;
}
struct Readback{
    ComPtr<ID3D12Resource> buffer;D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 n{};
    Readback(ID3D12Device* d,ID3D12GraphicsCommandList* list,ID3D12Resource* tex){
        auto desc=tex->GetDesc();d->GetCopyableFootprints(&desc,0,1,0,&fp,nullptr,nullptr,&n);
        buffer=buf(d,n,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        trans(list,tex,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=tex;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.pResource=buffer.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=fp;
        list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        trans(list,tex,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    std::vector<std::uint16_t> data(size_t w,size_t h){
        D3D12_RANGE range{0,size_t(n)};BYTE* addr{};ck(buffer->Map(0,&range,reinterpret_cast<void**>(&addr)));
        std::vector<std::uint16_t> out(w*h);
        for(size_t y=0;y<h;++y)std::memcpy(out.data()+w*y,addr+fp.Offset+y*fp.Footprint.RowPitch,w*2);
        D3D12_RANGE empty{};buffer->Unmap(0,&empty);return out;
    }
};
int main()try{
    const auto [w,h]=flvr::preview::recommended_extent(1500,1100,flvr::preview::maxEyePixels);
    ComPtr<IDXGIFactory6> f;ComPtr<IDXGIAdapter1> adapter;ComPtr<ID3D12Device> d;ComPtr<ID3D12CommandQueue> q;
    ck(CreateDXGIFactory2(0,IID_PPV_ARGS(&f)));ck(f->EnumWarpAdapter(IID_PPV_ARGS(&adapter)));
    ck(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_12_0,IID_PPV_ARGS(&d)));D3D12_COMMAND_QUEUE_DESC qc{};ck(d->CreateCommandQueue(&qc,IID_PPV_ARGS(&q)));
    ComPtr<ID3D12CommandAllocator> fresh;ComPtr<ID3D12GraphicsCommandList> cmd;
    ck(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&fresh)));ck(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,fresh.Get(),nullptr,IID_PPV_ARGS(&cmd)));
    ComPtr<ID3D12Fence> fence;ck(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));
    std::array<ComPtr<ID3D12Resource>,2> eyes,uploads;std::array<std::vector<std::uint16_t>,2> raw;
    D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;td.Width=w;td.Height=h;td.Format=DXGI_FORMAT_R11G11B10_FLOAT;
    td.DepthOrArraySize=td.MipLevels=td.SampleDesc.Count=1;
    D3D12_HEAP_PROPERTIES def{};def.Type=D3D12_HEAP_TYPE_DEFAULT;def.CreationNodeMask=def.VisibleNodeMask=1;
    for(UINT i=0;i<2;++i){
        raw[i].resize(size_t(w)*h*4);
        ck(d->CreateCommittedResource(&def,D3D12_HEAP_FLAG_NONE,&td,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&eyes[i])));
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 n{};d->GetCopyableFootprints(&td,0,1,0,&fp,nullptr,nullptr,&n);
        uploads[i]=buf(d.Get(),n,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);BYTE* ptr{};D3D12_RANGE empty{};
        ck(uploads[i]->Map(0,&empty,reinterpret_cast<void**>(&ptr)));
        for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
            auto* v=&raw[i][4*(size_t(y)*w+x)];
            // Deliberately different native-resolution one-pixel patterns in the two eyes.
            const unsigned seed=(x^y^i)&1;
            v[0]=seed?0x2800:0x1c00;
            v[1]=i?0x1800:0x2400;
            v[2]=((x/7+y/13+i)%3)?0x2000:0x3000;
            v[3]=0x3c00;
            reinterpret_cast<UINT*>(ptr+y*fp.Footprint.RowPitch)[x]=(UINT(v[0])>>4)|((UINT(v[1])>>4)<<11)|((UINT(v[2])>>5)<<22);
        }
        uploads[i]->Unmap(0,nullptr);
        D3D12_TEXTURE_COPY_LOCATION from{},to{};from.pResource=uploads[i].Get();from.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;from.PlacedFootprint=fp;
        to.pResource=eyes[i].Get();to.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;cmd->CopyTextureRegion(&to,0,0,0,&from,nullptr);
        trans(cmd.Get(),eyes[i].Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    flvr::StereoExposure meter(d.Get());flvr::LinearEyeSlot slot(d.Get());flvr::PackedEyeConverter conv(d.Get());
    std::array<ID3D12Resource*,2> colors{eyes[0].Get(),eyes[1].Get()};
    auto* gain=meter.record(cmd.Get(),0,colors,1.f/60.f);conv.record(cmd.Get(),slot,colors,gain);
    Readback meterValue(d.Get(),cmd.Get(),gain),left(d.Get(),cmd.Get(),slot.output(0)),right(d.Get(),cmd.Get(),slot.output(1));
    ck(cmd->Close());ID3D12CommandList* lists[]{cmd.Get()};q->ExecuteCommandLists(1,lists);ck(q->Signal(fence.Get(),1));ck(fence->SetEventOnCompletion(1,nullptr));
    ck(d->GetDeviceRemovedReason());float exposure=XMConvertHalfToFloat(meterValue.data(1,1)[0]);if(!(exposure>0&&std::isfinite(exposure)))throw std::runtime_error("Invalid GPU gain");
    double largest=0;size_t checked=0;
    for(UINT i=0;i<2;++i){
        auto final=(i?right:left).data(w*4,h);
        for(size_t at=0;at<final.size();at+=4){
            std::array<float,3> v{};for(UINT c=0;c<3;++c)v[c]=XMConvertHalfToFloat(raw[i][at+c])*exposure;
            float scale=1+*std::max_element(v.begin(),v.end());
            for(UINT c=0;c<3;++c){largest=std::max(largest,std::abs(double(XMConvertHalfToFloat(final[at+c]))-v[c]/scale));++checked;}
            if(final[at+3]!=0x3c00)throw std::runtime_error("Unexpected alpha");
        }
    }
    std::cout<<w<<"x"<<h<<" per eye, shared GPU gain "<<exposure<<" ("<<std::log2(exposure)<<" EV), checked "<<checked<<" RGB samples, maximum linear error "<<largest<<"\n";
    if(largest>.001)throw std::runtime_error("GPU results differ from reference curve");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
