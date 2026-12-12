// SPDX-License-Identifier: GPL-3.0-or-later
#include "linear_eye.hpp"
#include <d3dcompiler.h>
#include <sstream>
#include <cmath>
#include <stdexcept>
#include <system_error>

namespace flvr {
using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT hr,const char* what) {
    if(FAILED(hr)) throw std::system_error(static_cast<int>(hr),std::system_category(),what);
}
constexpr char shader[]=R"(
Texture2D<float3> colorInput : register(t0);
Texture2D<float> sharedGain : register(t1);
cbuffer Mode : register(b0) { uint graded; float referenceScale; };
float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 uv=float2((id << 1) & 2, id & 2);
    return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
float4 ps(float4 pos : SV_Position) : SV_Target {
    float3 rgb=colorInput.Load(int3(int2(pos.xy),0));
    if(graded!=0) {
        rgb=max(rgb,0)*(sharedGain.Load(int3(0,0,0))*referenceScale);
        rgb/=1+max(rgb.r,max(rgb.g,rgb.b));
    }
    return float4(rgb,1.0);
}
)";
ComPtr<ID3DBlob> compile(const char* entry,const char* profile) {
    ComPtr<ID3DBlob> object,errors;
    const auto hr=D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,entry,profile,
                            D3DCOMPILE_ENABLE_STRICTNESS,0,&object,&errors);
    if(FAILED(hr) && errors) throw std::runtime_error(static_cast<const char*>(errors->GetBufferPointer()));
    check(hr,"Compile packed-eye copy shader");
    return object;
}
ComPtr<ID3D12DescriptorHeap> heap(ID3D12Device* device,D3D12_DESCRIPTOR_HEAP_TYPE type,bool visible) {
    D3D12_DESCRIPTOR_HEAP_DESC desc{};
    desc.Type=type;
    desc.NumDescriptors=visible?3:2;
    desc.Flags=visible?D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE:D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    ComPtr<ID3D12DescriptorHeap> out;
    check(device->CreateDescriptorHeap(&desc,IID_PPV_ARGS(&out)),"Create eye descriptor heap");
    return out;
}
void transition(ID3D12GraphicsCommandList* list,ID3D12Resource* output,
                D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition={output,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};
    list->ResourceBarrier(1,&barrier);
}
ComPtr<ID3D12Device> parent_device(ID3D12DeviceChild* child) {
    ComPtr<ID3D12Device> parent;
    check(child->GetDevice(IID_PPV_ARGS(&parent)),"Get parent D3D12 device");
    return parent;
}
ComPtr<IUnknown> identity(ID3D12Device* device) {
    ComPtr<IUnknown> result;
    check(device->QueryInterface(IID_PPV_ARGS(&result)),"Get canonical device identity");
    return result;
}
}
LinearEyeSlot::LinearEyeSlot(ID3D12Device* input):device(input) {
    if(!input) throw std::invalid_argument("No D3D12 device");
    srvs=heap(input,D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,true);
    rtvs=heap(input,D3D12_DESCRIPTOR_HEAP_TYPE_RTV,false);
}
PackedEyeConverter::PackedEyeConverter(ID3D12Device* input):device(input) {
    if(!device) throw std::invalid_argument("No D3D12 device");
    D3D12_DESCRIPTOR_RANGE ranges[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,1,0,0}};
    D3D12_ROOT_PARAMETER params[3]{};
    for(unsigned i=0;i<2;++i){
        params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[i].DescriptorTable={1,&ranges[i]};params[i].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
    }
    params[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[2].Constants={0,0,2};params[2].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC sig{3,params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ComPtr<ID3DBlob> blob,errors;
    check(D3D12SerializeRootSignature(&sig,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&errors),"Serialize eye root signature");
    check(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"Create eye root signature");
    // Shader bytecode can be reused across device and projection changes.
    static const auto vertex=compile("vs","vs_5_0");
    static const auto pixel=compile("ps","ps_5_0");
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature=root.Get();
    desc.VS={vertex->GetBufferPointer(),vertex->GetBufferSize()};
    desc.PS={pixel->GetBufferPointer(),pixel->GetBufferSize()};
    desc.SampleMask=UINT_MAX;
    desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
    desc.RasterizerState.DepthClipEnable=TRUE;
    auto& target=desc.BlendState.RenderTarget[0];
    target.SrcBlend=target.SrcBlendAlpha=D3D12_BLEND_ONE;
    target.DestBlend=target.DestBlendAlpha=D3D12_BLEND_ZERO;
    target.BlendOp=target.BlendOpAlpha=D3D12_BLEND_OP_ADD;
    target.LogicOp=D3D12_LOGIC_OP_NOOP;
    target.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
    desc.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
    desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.NumRenderTargets=1;
    desc.RTVFormats[0]=DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.SampleDesc.Count=1;
    check(device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&pso)),"Create packed to FP16 pipeline");
}
void PackedEyeConverter::record(ID3D12GraphicsCommandList* list,LinearEyeSlot& slot,
                                const std::array<ID3D12Resource*,2>& images,ID3D12Resource* gain,float referenceScale) const {
    if(!std::isfinite(referenceScale)||referenceScale<.125f||referenceScale>2.829f)
        throw std::invalid_argument("Invalid shared stereo correction");
    if(!list || !images[0] || !images[1] || images[0]==images[1] ||
       list->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT || slot.device.Get()!=device.Get())
        throw std::invalid_argument("Expected an eye pair, matching slot and a direct command list");
    auto listDevice=identity(parent_device(list).Get());
    auto expected=identity(device.Get());
    if(listDevice.Get()!=expected.Get()) throw std::invalid_argument("Command list device mismatch");
    auto desc=images[0]->GetDesc();
    for(size_t eye=0;eye<images.size();++eye) {
        auto* image=images[eye];
        const auto d=image->GetDesc();
        auto actual=parent_device(image);
        auto actualIdentity=identity(actual.Get());
        if(actualIdentity.Get()!=expected.Get() || d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
           d.DepthOrArraySize!=1 || d.SampleDesc.Count!=1 || d.Format!=DXGI_FORMAT_R11G11B10_FLOAT ||
           !d.Width || !d.Height || d.Width>16384 || d.Height>16384 ||
           d.Width!=desc.Width || d.Height!=desc.Height || (d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))
        {
            auto a=actual->GetAdapterLuid(), b=device->GetAdapterLuid();
            std::ostringstream message;
            message<<"Incompatible eye "<<eye<<" D3D12 resource, canonical device "<<actualIdentity.Get()
                   <<" expected "<<expected.Get()<<", LUID "<<a.HighPart<<"/"<<a.LowPart
                   <<" expected "<<b.HighPart<<"/"<<b.LowPart<<", dimension "<<d.Dimension
                   <<", width "<<d.Width<<", height "<<d.Height<<", layers "<<d.DepthOrArraySize
                   <<", format "<<d.Format<<", sample count "<<d.SampleDesc.Count<<", flags "<<d.Flags;
            throw std::invalid_argument(message.str());
        }
    }
    if(slot.width!=desc.Width || slot.height!=desc.Height) {
        D3D12_RESOURCE_DESC out=desc;
        out.Alignment=0; out.MipLevels=1; out.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        out.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET; out.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        D3D12_HEAP_PROPERTIES props{};
        props.Type=D3D12_HEAP_TYPE_DEFAULT; props.CreationNodeMask=props.VisibleNodeMask=1;
        decltype(slot.outputs) fresh{};
        for(auto& tex:fresh)
            check(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&out,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(&tex)),"Create FP16 eye");
        slot.outputs=std::move(fresh);
        slot.width=static_cast<UINT>(desc.Width); slot.height=desc.Height;
        auto handle=slot.rtvs->GetCPUDescriptorHandleForHeapStart();
        for(auto& tex:slot.outputs) {
            device->CreateRenderTargetView(tex.Get(),nullptr,handle);
            handle.ptr+=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        }
    }
    D3D12_VIEWPORT view{0,0,float(slot.width),float(slot.height),0,1};
    D3D12_RECT rect{0,0,LONG(slot.width),LONG(slot.height)};
    list->SetPipelineState(pso.Get()); list->SetGraphicsRootSignature(root.Get());
    ID3D12DescriptorHeap* heapList[]{slot.srvs.Get()};
    list->SetDescriptorHeaps(1,heapList);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->RSSetViewports(1,&view); list->RSSetScissorRects(1,&rect);
    auto srv=slot.srvs->GetCPUDescriptorHandleForHeapStart();
    auto gpu=slot.srvs->GetGPUDescriptorHandleForHeapStart();
    auto rtv=slot.rtvs->GetCPUDescriptorHandleForHeapStart();
    const auto stride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    auto gainGpu=gpu;gainGpu.ptr+=2*stride;
    if(!slot.gainBound || slot.lastGain.Get()!=gain){
        auto dest=srv;dest.ptr+=2*stride;
        D3D12_SHADER_RESOURCE_VIEW_DESC exposure{};
        exposure.Format=DXGI_FORMAT_R16_FLOAT;exposure.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        exposure.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;exposure.Texture2D.MipLevels=1;
        if(gain){
            const auto g=gain->GetDesc();
            if(g.Width!=1||g.Height!=1||g.Format!=DXGI_FORMAT_R16_FLOAT||identity(parent_device(gain).Get()).Get()!=expected.Get())
                throw std::invalid_argument("Unexpected shared exposure surface");
        }
        device->CreateShaderResourceView(gain,&exposure,dest);slot.lastGain=gain;slot.gainBound=true;
    }
    list->SetGraphicsRootDescriptorTable(1,gainGpu);
    const struct {UINT graded;float scale;} mode{gain?1u:0u,referenceScale};
    list->SetGraphicsRoot32BitConstants(2,2,&mode,0);
    for(unsigned i=0;i<2;++i) {
        if(slot.inputs[i].Get()!=images[i]) {
            device->CreateShaderResourceView(images[i],nullptr,srv);
            slot.inputs[i]=images[i];
        }
        auto* output=slot.outputs[i].Get();
        transition(list,output,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
        list->OMSetRenderTargets(1,&rtv,FALSE,nullptr);
        list->SetGraphicsRootDescriptorTable(0,gpu);
        list->DrawInstanced(3,1,0,0);
        transition(list,output,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        srv.ptr+=stride;gpu.ptr+=stride;
        rtv.ptr+=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    }
}
}
