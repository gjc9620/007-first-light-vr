// SPDX-License-Identifier: GPL-3.0-or-later
#include "stereo_exposure.hpp"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <system_error>
namespace flvr {
using Microsoft::WRL::ComPtr;
namespace {
void checked(HRESULT hr,const char* stage){if(FAILED(hr))throw std::system_error(int(hr),std::system_category(),stage);}
constexpr char code[]=R"(
Texture2D<float3> leftEye : register(t0);
Texture2D<float3> rightEye : register(t1);
Texture2D<float> previous : register(t2);
cbuffer Exposure : register(b0) { float seconds; float biasEV; uint hasHistory; uint padX; uint padY; };
float4 vs(uint i:SV_VertexID):SV_Position {
    float2 corner=float2((i<<1)&2,i&2);return float4(corner*float2(2,-2)+float2(-1,1),0,1);
}
float4 ps(float4 pos:SV_Position):SV_Target {
    uint w,h;leftEye.GetDimensions(w,h);
    // A full-width fallback and its fitted version must sample identical rays.
    uint2 origin=uint2(padX,padY);
    uint2 field=uint2(w,h)-2*origin;
    float sum=0,weight=0;
    for(uint y=0;y<12;++y)for(uint x=0;x<16;++x) {
        float2 uv=(float2(x,y)+0.5)/float2(16,12);
        int3 p=int3(origin+min(uint2(uv*float2(field)),field-1),0);
        float3 c=(leftEye.Load(p)+rightEye.Load(p))*0.5;
        float lum=dot(c,float3(.2126,.7152,.0722));
        if(lum>1e-7 && lum<1e6){
            float2 centered=uv*2-1;
            float wt=1.0-.3*dot(centered,centered);
            sum+=wt*clamp(log2(lum),-18.0,10.0);weight+=wt;
        }
    }
    // Middle grey in the displayed image after the highlight roll-off. Both eyes
    // share this measurement, including when one sees a bright disocclusion.
    float old=hasHistory?clamp(previous.Load(int3(0,0,0)),1.0/256,8192.0):1.0;
    float ev=weight>0?clamp(log2(.11)+biasEV-sum/weight,-8.0,13.0):log2(old);
    if(hasHistory)ev=lerp(log2(old),ev,1-exp(-seconds*(ev<log2(old)?5.0:2.0)));
    return float4(exp2(ev),0,0,1);
}
)";
ComPtr<ID3DBlob> compile(const char* entry,const char* profile){
    ComPtr<ID3DBlob> out,errors;
    auto hr=D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,entry,profile,D3DCOMPILE_ENABLE_STRICTNESS,0,&out,&errors);
    if(FAILED(hr)&&errors)throw std::runtime_error(static_cast<const char*>(errors->GetBufferPointer()));
    checked(hr,"Compile exposure shader");return out;
}
void transition(ID3D12GraphicsCommandList* cmd,ID3D12Resource* r,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;b.Transition={r,0,from,to};cmd->ResourceBarrier(1,&b);
}
ComPtr<ID3D12DescriptorHeap> make_heap(ID3D12Device* d,D3D12_DESCRIPTOR_HEAP_TYPE type,UINT count,bool visible){
    D3D12_DESCRIPTOR_HEAP_DESC desc{};desc.Type=type;desc.NumDescriptors=count;desc.Flags=visible?D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE:D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    ComPtr<ID3D12DescriptorHeap> heap;checked(d->CreateDescriptorHeap(&desc,IID_PPV_ARGS(&heap)),"Make metering heap");return heap;
}
}
StereoExposure::StereoExposure(ID3D12Device* gpu):device(gpu){
    if(!gpu)throw std::invalid_argument("Expected a GPU for eye exposure");
    D3D12_DESCRIPTOR_RANGE ranges[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,2,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,2,0,0}};
    D3D12_ROOT_PARAMETER params[3]{};
    for(unsigned i=0;i<2;++i){
        params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;params[i].DescriptorTable={1,&ranges[i]};
        params[i].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
    }
    params[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;params[2].Constants={0,0,5};params[2].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC signature{3,params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ComPtr<ID3DBlob> binary;checked(D3D12SerializeRootSignature(&signature,D3D_ROOT_SIGNATURE_VERSION_1,&binary,nullptr),"Serialize exposure signature");
    checked(gpu->CreateRootSignature(0,binary->GetBufferPointer(),binary->GetBufferSize(),IID_PPV_ARGS(&root)),"Create exposure signature");
    static const auto v=compile("vs","vs_5_0");
    static const auto p=compile("ps","ps_5_0");
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature=root.Get();desc.VS={v->GetBufferPointer(),v->GetBufferSize()};desc.PS={p->GetBufferPointer(),p->GetBufferSize()};
    desc.SampleMask=UINT_MAX;desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;desc.NumRenderTargets=1;
    desc.RTVFormats[0]=DXGI_FORMAT_R16_FLOAT;desc.SampleDesc.Count=1;desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
    desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;desc.RasterizerState.DepthClipEnable=TRUE;
    auto& r=desc.BlendState.RenderTarget[0];r.SrcBlend=r.SrcBlendAlpha=D3D12_BLEND_ONE;r.DestBlend=r.DestBlendAlpha=D3D12_BLEND_ZERO;
    r.BlendOp=r.BlendOpAlpha=D3D12_BLEND_OP_ADD;r.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_RED;r.LogicOp=D3D12_LOGIC_OP_NOOP;
    desc.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
    checked(gpu->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&pipeline)),"Create shared exposure pipeline");
    D3D12_HEAP_PROPERTIES mem{};mem.Type=D3D12_HEAP_TYPE_DEFAULT;mem.CreationNodeMask=mem.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC g{};g.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;g.Width=g.Height=g.DepthOrArraySize=g.MipLevels=g.SampleDesc.Count=1;
    g.Format=DXGI_FORMAT_R16_FLOAT;g.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    rtvs=make_heap(gpu,D3D12_DESCRIPTOR_HEAP_TYPE_RTV,2,false);auto dest=rtvs->GetCPUDescriptorHandleForHeapStart();
    for(auto& tex:history){
        checked(gpu->CreateCommittedResource(&mem,D3D12_HEAP_FLAG_NONE,&g,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(&tex)),"Allocate exposure history");
        gpu->CreateRenderTargetView(tex.Get(),nullptr,dest);dest.ptr+=gpu->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    }
    for(auto& s:slots){
        s.heap=make_heap(gpu,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,4,true);
        const auto step=gpu->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        auto handle=s.heap->GetCPUDescriptorHandleForHeapStart();handle.ptr+=2*step;
        for(auto& tex:history){gpu->CreateShaderResourceView(tex.Get(),nullptr,handle);handle.ptr+=step;}
    }
}
ID3D12Resource* StereoExposure::record(ID3D12GraphicsCommandList* cmd,unsigned index,const std::array<ID3D12Resource*,2>& colors,float seconds,float correction,std::array<UINT,2> inset){
    if(!cmd||cmd->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT||index>=slots.size()||!colors[0]||!colors[1]||colors[0]==colors[1]||
       !std::isfinite(seconds)||!std::isfinite(correction))throw std::invalid_argument("Invalid stereo metering inputs");
    if(inset[0]||inset[1]){
        for(auto* image:colors){
            const auto d=image->GetDesc();
            if(uint64_t(inset[0])*2>=d.Width||uint64_t(inset[1])*2>=d.Height)
                throw std::invalid_argument("Meter inset leaves no image");
        }
    }
    auto& slot=slots[index];
    const auto step=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    auto dest=slot.heap->GetCPUDescriptorHandleForHeapStart();
    for(unsigned i=0;i<2;++i){
        if(slot.inputs[i].Get()!=colors[i]){
            auto d=colors[i]->GetDesc();ComPtr<ID3D12Device> parent;checked(colors[i]->GetDevice(IID_PPV_ARGS(&parent)),"Check metering device");
            ComPtr<IUnknown> actual,expected;checked(device.As(&expected),"Get native meter identity");checked(parent.As(&actual),"Get native color identity");
            if(actual.Get()!=expected.Get()||d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||d.Format!=DXGI_FORMAT_R11G11B10_FLOAT||
               d.DepthOrArraySize!=1||d.MipLevels!=1||d.SampleDesc.Count!=1)throw std::invalid_argument("Invalid metering surface");
            device->CreateShaderResourceView(colors[i],nullptr,dest);slot.inputs[i]=colors[i];
        }
        dest.ptr+=step;
    }
    const auto previous=writeIndex^1;auto* gain=history[writeIndex].Get();
    transition(cmd,gain,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
    cmd->SetPipelineState(pipeline.Get());cmd->SetGraphicsRootSignature(root.Get());
    ID3D12DescriptorHeap* heaps[]{slot.heap.Get()};cmd->SetDescriptorHeaps(1,heaps);
    auto table=slot.heap->GetGPUDescriptorHandleForHeapStart();cmd->SetGraphicsRootDescriptorTable(0,table);table.ptr+=(2+previous)*step;
    cmd->SetGraphicsRootDescriptorTable(1,table);
    const struct{float dt,bias;UINT has,x,y;}constants{std::clamp(seconds,0.f,1.f),std::clamp(correction,-8.f,8.f),validHistory?1u:0u,inset[0],inset[1]};
    cmd->SetGraphicsRoot32BitConstants(2,5,&constants,0);
    const D3D12_VIEWPORT vp{0,0,1,1,0,1};const D3D12_RECT area{0,0,1,1};cmd->RSSetViewports(1,&vp);cmd->RSSetScissorRects(1,&area);
    auto rtv=rtvs->GetCPUDescriptorHandleForHeapStart();rtv.ptr+=writeIndex*device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    cmd->OMSetRenderTargets(1,&rtv,FALSE,nullptr);cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);cmd->DrawInstanced(3,1,0,0);
    transition(cmd,gain,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    writeIndex=previous;validHistory=true;return gain;
}
}
