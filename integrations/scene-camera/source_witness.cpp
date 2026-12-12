// SPDX-License-Identifier: GPL-3.0-or-later
#include "source_witness.hpp"
#include <d3dcompiler.h>
#include <cstring>
#include <stdexcept>
#include <string>
namespace flvr::witness {
using Microsoft::WRL::ComPtr;
namespace{
void check(HRESULT h,const char* why){if(FAILED(h))throw std::runtime_error(std::string(why)+" HRESULT "+std::to_string(h));}
constexpr char shader[]=R"(
Texture2D<float3> leftEye : register(t0);
Texture2D<float3> rightEye : register(t1);
float4 vs(uint i:SV_VertexID):SV_Position {
    float2 uv=float2((i<<1)&2,i&2);return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
uint packed(float3 v) {
    uint3 halfBits=f32tof16(v);
    return ((halfBits.x>>4)&2047) | (((halfBits.y>>4)&2047)<<11) | (((halfBits.z>>5)&1023)<<22);
}
uint2 ps(float4 pos:SV_Position):SV_Target {
    uint w,h;leftEye.GetDimensions(w,h);
    int3 cell=int3(min((uint2(pos.xy)*2+1)*uint2(w,h)/32,uint2(w-1,h-1)),0);
    return uint2(packed(leftEye.Load(cell)),packed(rightEye.Load(cell)));
})";
ComPtr<ID3DBlob> compile(const char* entry,const char* profile){
    ComPtr<ID3DBlob> result,errors;auto hr=D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,entry,profile,D3DCOMPILE_ENABLE_STRICTNESS,0,&result,&errors);
    if(FAILED(hr)&&errors)throw std::runtime_error(static_cast<const char*>(errors->GetBufferPointer()));check(hr,"compile source witness");return result;
}
void transition(ID3D12GraphicsCommandList* list,ID3D12Resource* r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){
    D3D12_RESOURCE_BARRIER t{};t.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;t.Transition={r,0,a,b};list->ResourceBarrier(1,&t);
}
}
Slot::Slot(ID3D12Device* device){
    D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;heap.NumDescriptors=2;
    heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;check(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&srvs)),"source witness SRV heap");
    heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;heap.NumDescriptors=1;heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    check(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&rtv)),"source witness RTV heap");
    D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=hp.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=desc.Height=edge;
    desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;desc.Format=DXGI_FORMAT_R32G32_UINT;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COPY_SOURCE,nullptr,IID_PPV_ARGS(&target)),"source witness target");
    device->CreateRenderTargetView(target.Get(),nullptr,rtv->GetCPUDescriptorHandleForHeapStart());
    device->GetCopyableFootprints(&desc,0,1,0,&footprint,nullptr,nullptr,&bytes);desc={};
    hp.Type=D3D12_HEAP_TYPE_READBACK;desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=bytes;
    desc.Height=desc.MipLevels=desc.DepthOrArraySize=desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&readback)),"source witness readback");
}
Samples Slot::read_after_fence()const{
    Samples out{};D3D12_RANGE range{0,static_cast<SIZE_T>(bytes)};BYTE* mapped{};
    check(readback->Map(0,&range,reinterpret_cast<void**>(&mapped)),"map source witness");
    for(UINT y=0;y<edge;++y){
        auto* rows=reinterpret_cast<const uint32_t*>(mapped+footprint.Offset+y*footprint.Footprint.RowPitch);
        for(UINT x=0;x<edge;++x)for(unsigned eye=0;eye<2;++eye)out[eye][edge*y+x]=rows[2*x+eye];
    }
    D3D12_RANGE none{};readback->Unmap(0,&none);return out;
}
Sampler::Sampler(ID3D12Device* dev):device(dev){
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,2,0,0,0};
    D3D12_ROOT_PARAMETER parameter{};parameter.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameter.DescriptorTable={1,&range};parameter.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rs{1,&parameter,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};ComPtr<ID3DBlob> blob;
    check(D3D12SerializeRootSignature(&rs,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr),"serialize source witness");
    check(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"source witness signature");
    static const auto vs=compile("vs","vs_5_0");
    static const auto ps=compile("ps","ps_5_0");
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};d.pRootSignature=root.Get();d.VS={vs->GetBufferPointer(),vs->GetBufferSize()};d.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
    d.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;d.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;d.RasterizerState.DepthClipEnable=TRUE;
    auto& rt=d.BlendState.RenderTarget[0];rt.SrcBlend=rt.SrcBlendAlpha=D3D12_BLEND_ONE;rt.DestBlend=rt.DestBlendAlpha=D3D12_BLEND_ZERO;rt.BlendOp=rt.BlendOpAlpha=D3D12_BLEND_OP_ADD;
    rt.LogicOp=D3D12_LOGIC_OP_NOOP;rt.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;d.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
    d.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;d.SampleMask=UINT_MAX;d.NumRenderTargets=1;d.RTVFormats[0]=DXGI_FORMAT_R32G32_UINT;d.SampleDesc.Count=1;
    check(device->CreateGraphicsPipelineState(&d,IID_PPV_ARGS(&pso)),"source witness pipeline");
}
void Sampler::record(ID3D12GraphicsCommandList* list,Slot& slot,const std::array<ID3D12Resource*,2>& eyes){
    auto srv=slot.srvs->GetCPUDescriptorHandleForHeapStart();auto stride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for(auto* r:eyes){device->CreateShaderResourceView(r,nullptr,srv);srv.ptr+=stride;}
    transition(list,slot.target.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
    list->SetPipelineState(pso.Get());list->SetGraphicsRootSignature(root.Get());ID3D12DescriptorHeap* heaps[]{slot.srvs.Get()};list->SetDescriptorHeaps(1,heaps);
    auto rtv=slot.rtv->GetCPUDescriptorHandleForHeapStart();list->OMSetRenderTargets(1,&rtv,FALSE,nullptr);
    list->SetGraphicsRootDescriptorTable(0,slot.srvs->GetGPUDescriptorHandleForHeapStart());list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D12_VIEWPORT viewport{0,0,float(edge),float(edge),0,1};D3D12_RECT rect{0,0,edge,edge};list->RSSetViewports(1,&viewport);list->RSSetScissorRects(1,&rect);list->DrawInstanced(3,1,0,0);
    transition(list,slot.target.Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION a{},b{};a.pResource=slot.target.Get();a.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    b.pResource=slot.readback.Get();b.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;b.PlacedFootprint=slot.footprint;list->CopyTextureRegion(&b,0,0,0,&a,nullptr);
}
}
