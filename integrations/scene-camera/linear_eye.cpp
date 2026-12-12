// SPDX-License-Identifier: GPL-3.0-or-later
#include "linear_eye.hpp"
#include "eye_shaders/bytecode.hpp"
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
    deviceIdentity=identity(input);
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
    const auto shaders=eye_shaders::linearEye();
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature=root.Get();
    desc.VS=shaders.vertex;
    desc.PS=shaders.pixel;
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
void LinearEyeSlot::bindInputs(const std::array<ID3D12Resource*,2>& images,IUnknown* expectedDevice) {
    // These strong references pin the ordered pair. A resource's device and
    // description cannot change, even when its contents change every frame.
    if(inputs[0].Get()==images[0] && inputs[1].Get()==images[1])return;
    auto desc=images[0]->GetDesc();
    for(size_t eye=0;eye<images.size();++eye) {
        auto* image=images[eye];
        const auto d=eye==0?desc:image->GetDesc();
        auto actual=parent_device(image);
        auto actualIdentity=identity(actual.Get());
        if(actualIdentity.Get()!=expectedDevice || d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
           d.DepthOrArraySize!=1 || d.SampleDesc.Count!=1 || d.Format!=DXGI_FORMAT_R11G11B10_FLOAT ||
           !d.Width || !d.Height || d.Width>16384 || d.Height>16384 ||
           d.Width!=desc.Width || d.Height!=desc.Height || (d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))
        {
            auto a=actual->GetAdapterLuid(), b=device->GetAdapterLuid();
            std::ostringstream message;
            message<<"Incompatible eye "<<eye<<" D3D12 resource, canonical device "<<actualIdentity.Get()
                   <<" expected "<<expectedDevice<<", LUID "<<a.HighPart<<"/"<<a.LowPart
                   <<" expected "<<b.HighPart<<"/"<<b.LowPart<<", dimension "<<d.Dimension
                   <<", width "<<d.Width<<", height "<<d.Height<<", layers "<<d.DepthOrArraySize
                   <<", format "<<d.Format<<", sample count "<<d.SampleDesc.Count<<", flags "<<d.Flags;
            throw std::invalid_argument(message.str());
        }
    }
    if(width!=desc.Width || height!=desc.Height) {
        D3D12_RESOURCE_DESC out=desc;
        out.Alignment=0; out.MipLevels=1; out.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        out.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET; out.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        D3D12_HEAP_PROPERTIES props{};
        props.Type=D3D12_HEAP_TYPE_DEFAULT; props.CreationNodeMask=props.VisibleNodeMask=1;
        decltype(outputs) fresh{};
        for(auto& tex:fresh)
            check(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&out,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(&tex)),"Create FP16 eye");
        outputs=std::move(fresh);
        width=static_cast<UINT>(desc.Width); height=desc.Height;
        auto handle=rtvs->GetCPUDescriptorHandleForHeapStart();
        for(auto& tex:outputs) {
            device->CreateRenderTargetView(tex.Get(),nullptr,handle);
            handle.ptr+=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        }
    }
    auto srv=srvs->GetCPUDescriptorHandleForHeapStart();
    const auto stride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for(unsigned i=0;i<2;++i){
        if(inputs[i].Get()!=images[i]){
            device->CreateShaderResourceView(images[i],nullptr,srv);
            inputs[i]=images[i];
        }
        srv.ptr+=stride;
    }
}
void PackedEyeConverter::prepare(LinearEyeSlot& slot,const std::array<ID3D12Resource*,2>& images) const {
    if(!images[0]||!images[1]||images[0]==images[1]||slot.device.Get()!=device.Get())
        throw std::invalid_argument("Expected a distinct eye pair and a matching slot");
    slot.bindInputs(images,deviceIdentity.Get());
}
void PackedEyeConverter::record(ID3D12GraphicsCommandList* list,LinearEyeSlot& slot,
                                const std::array<ID3D12Resource*,2>& images,ID3D12Resource* gain,float referenceScale) const {
    if(!std::isfinite(referenceScale)||referenceScale<.125f||referenceScale>2.829f)
        throw std::invalid_argument("Invalid shared stereo correction");
    if(!list || list->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT)
        throw std::invalid_argument("Expected a direct command list");
    if(identity(parent_device(list).Get()).Get()!=deviceIdentity.Get())
        throw std::invalid_argument("Command list device mismatch");
    const bool gainChanged=!slot.gainBound || slot.lastGain.Get()!=gain;
    if(gainChanged && gain){
        const auto g=gain->GetDesc();
        if(g.Width!=1||g.Height!=1||g.Format!=DXGI_FORMAT_R16_FLOAT||identity(parent_device(gain).Get()).Get()!=deviceIdentity.Get())
            throw std::invalid_argument("Unexpected shared exposure surface");
    }
    prepare(slot,images);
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
    if(gainChanged){
        auto dest=srv;dest.ptr+=2*stride;
        D3D12_SHADER_RESOURCE_VIEW_DESC exposure{};
        exposure.Format=DXGI_FORMAT_R16_FLOAT;exposure.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        exposure.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;exposure.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(gain,&exposure,dest);slot.lastGain=gain;slot.gainBound=true;
    }
    list->SetGraphicsRootDescriptorTable(1,gainGpu);
    const struct {UINT graded;float scale;} mode{gain?1u:0u,referenceScale};
    list->SetGraphicsRoot32BitConstants(2,2,&mode,0);
    for(unsigned i=0;i<2;++i) {
        auto* output=slot.outputs[i].Get();
        transition(list,output,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_RENDER_TARGET);
        list->OMSetRenderTargets(1,&rtv,FALSE,nullptr);
        list->SetGraphicsRootDescriptorTable(0,gpu);
        list->DrawInstanced(3,1,0,0);
        transition(list,output,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        gpu.ptr+=stride;
        rtv.ptr+=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    }
}
}
