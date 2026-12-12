// SPDX-License-Identifier: GPL-3.0-or-later
#include "meter.hpp"
#include "meter_bytecode.inl"
#include <wrl/client.h>
#include <cmath>
#include <stdexcept>
#include <system_error>
#include <vector>

namespace flvr::meter {
using Microsoft::WRL::ComPtr;
namespace {
constexpr auto pixel=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
constexpr auto compute=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
constexpr auto unordered=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
constexpr UINT descriptorCount=12;
// Bits 0..3 correspond to primary, left eye, right eye and gain. The same
// selection controls entry and exit so foreign layouts never acquire legacy
// transitions on either side of compute. Scratch and output are owned here.
constexpr unsigned legacyInputs(D3D12_RESOURCE_STATES primary,bool sharedEyeLayout){
    return (primary==pixel?1u:0u) | (sharedEyeLayout?0u:6u) | 8u;
}
static_assert(legacyInputs(pixel,false)==15 && legacyInputs(pixel,true)==9);
static_assert(legacyInputs(D3D12_RESOURCE_STATE_GENERIC_READ,false)==14 && legacyInputs(D3D12_RESOURCE_STATE_GENERIC_READ,true)==8);
void check(HRESULT hr,const char* what){
    if(FAILED(hr))throw std::system_error(static_cast<int>(hr),std::system_category(),what);
}
D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};return b;
}
void order(ID3D12GraphicsCommandList* list,ID3D12Resource* r){
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;b.UAV.pResource=r;list->ResourceBarrier(1,&b);
}
ComPtr<ID3D12Resource> allocate(ID3D12Device* d,D3D12_RESOURCE_DIMENSION type,UINT w,UINT h,DXGI_FORMAT fmt,D3D12_RESOURCE_STATES initial){
    D3D12_HEAP_PROPERTIES mem{};mem.Type=D3D12_HEAP_TYPE_DEFAULT;mem.CreationNodeMask=mem.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=type;desc.Width=w;desc.Height=h;desc.DepthOrArraySize=1;desc.MipLevels=1;
    desc.Format=fmt;desc.SampleDesc.Count=1;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if(type==D3D12_RESOURCE_DIMENSION_BUFFER)desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> res;check(d->CreateCommittedResource(&mem,D3D12_HEAP_FLAG_NONE,&desc,initial,nullptr,IID_PPV_ARGS(&res)),"Create fixed exposure storage");
    return res;
}
}
struct FixedMeter::Impl{
    struct Slot {
        ComPtr<ID3D12DescriptorHeap> heap;
        ComPtr<ID3D12Resource> result;
        std::array<ComPtr<ID3D12Resource>,4> inputs;
        ComPtr<ID3D12GraphicsCommandList> lastList;
    };
    ComPtr<ID3D12Device> device;
    ComPtr<IUnknown> deviceId;
    ComPtr<ID3D12RootSignature> root;
    std::array<ComPtr<ID3D12PipelineState>,6> passes;
    std::array<ComPtr<ID3D12Resource>,2> reduced;
    ComPtr<ID3D12Resource> counts,scores,tiles;
    std::vector<Slot> slots;
    UINT increment{};
    D3D12_CPU_DESCRIPTOR_HANDLE handle(Slot& s,UINT number)const{
        auto h=s.heap->GetCPUDescriptorHandleForHeapStart();h.ptr+=SIZE_T(increment)*number;return h;
    }
    Impl(ID3D12Device* d,unsigned n):device(d){
        if(!d || (n!=3 && n!=4))throw std::invalid_argument("Expected a device and three or four fenced slots");
        check(d->QueryInterface(IID_PPV_ARGS(&deviceId)),"Get fixed meter device identity");
        increment=d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const D3D12_DESCRIPTOR_RANGE ranges[]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,6,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,6,0,0,6}};
        D3D12_ROOT_PARAMETER param[2]{};
        param[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;param[0].DescriptorTable={2,ranges};
        param[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;param[1].Constants={0,0,5};
        D3D12_STATIC_SAMPLER_DESC sm{};sm.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sm.AddressU=sm.AddressV=sm.AddressW=D3D12_TEXTURE_ADDRESS_MODE_BORDER;sm.BorderColor=D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK;
        sm.MaxLOD=D3D12_FLOAT32_MAX;sm.MaxAnisotropy=1;sm.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        D3D12_ROOT_SIGNATURE_DESC rs{2,param,1,&sm,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> bin,err;check(D3D12SerializeRootSignature(&rs,D3D_ROOT_SIGNATURE_VERSION_1,&bin,&err),"Serialize fixed meter root signature");
        check(d->CreateRootSignature(0,bin->GetBufferPointer(),bin->GetBufferSize(),IID_PPV_ARGS(&root)),"Create fixed meter root signature");
        static_assert(std::size(fixedMeterPasses)==std::tuple_size_v<decltype(passes)>);
        for(unsigned i=0;i<passes.size();++i){
            D3D12_COMPUTE_PIPELINE_STATE_DESC ps{};ps.pRootSignature=root.Get();ps.CS=fixedMeterPasses[i].code;
            check(d->CreateComputePipelineState(&ps,IID_PPV_ARGS(passes[i].GetAddressOf())),fixedMeterPasses[i].name);
        }
        for(auto& r:reduced)r=allocate(d,D3D12_RESOURCE_DIMENSION_TEXTURE2D,384,280,DXGI_FORMAT_R16G16B16A16_FLOAT,compute);
        counts=allocate(d,D3D12_RESOURCE_DIMENSION_BUFFER,8*4,1,DXGI_FORMAT_UNKNOWN,unordered);
        scores=allocate(d,D3D12_RESOURCE_DIMENSION_BUFFER,60*45*4,1,DXGI_FORMAT_UNKNOWN,unordered);
        tiles=allocate(d,D3D12_RESOURCE_DIMENSION_BUFFER,60*16,1,DXGI_FORMAT_UNKNOWN,unordered);
        slots.resize(n);
        for(auto& s:slots){
            D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.NumDescriptors=descriptorCount;
            hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;check(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&s.heap)),"Create fixed meter descriptors");
            s.result=allocate(d,D3D12_RESOURCE_DIMENSION_TEXTURE2D,1,1,DXGI_FORMAT_R32G32B32A32_FLOAT,pixel);
            for(UINT i=0;i<2;i++){
                d->CreateShaderResourceView(reduced[i].Get(),nullptr,handle(s,4+i));
                d->CreateUnorderedAccessView(reduced[i].Get(),nullptr,nullptr,handle(s,6+i));
            }
            auto buffer=[&](ID3D12Resource* r,UINT num,UINT stride,UINT index){
                D3D12_UNORDERED_ACCESS_VIEW_DESC u{};u.ViewDimension=D3D12_UAV_DIMENSION_BUFFER;
                u.Buffer.NumElements=num;u.Buffer.StructureByteStride=stride;d->CreateUnorderedAccessView(r,nullptr,&u,handle(s,index));
            };
            buffer(counts.Get(),8,4,8);buffer(scores.Get(),60*45,4,9);buffer(tiles.Get(),60,16,10);
            d->CreateUnorderedAccessView(s.result.Get(),nullptr,nullptr,handle(s,11));
        }
    }
    void requireSameDevice(ID3D12DeviceChild* child)const{
        ComPtr<ID3D12Device> owner;ComPtr<IUnknown> id;
        check(child->GetDevice(IID_PPV_ARGS(&owner)),"Get fixed meter object device");
        check(owner.As(&id),"Get fixed meter object device identity");
        if(id.Get()!=deviceId.Get())throw std::invalid_argument("Fixed meter object uses another native device");
    }
    void validate(ID3D12Resource* r,DXGI_FORMAT f,UINT w,UINT h)const{
        auto d=r->GetDesc();
        if(d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Format!=f || d.MipLevels!=1 || d.DepthOrArraySize!=1 ||
           d.SampleDesc.Count!=1 || (d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) || (w && d.Width!=w) || (h && d.Height!=h))
            throw std::invalid_argument("Wrong fixed meter texture format, size or sampling");
        requireSameDevice(r);
    }
    void record(ID3D12GraphicsCommandList* cmd,unsigned index,std::array<ID3D12Resource*,4> input,float primaryFov,float eyeFov,float aspect,
                D3D12_RESOURCE_STATES primaryState,bool sharedEyeLayout){
        if(!cmd || cmd->GetType()!=D3D12_COMMAND_LIST_TYPE_DIRECT || index>=slots.size() ||
           (primaryState!=pixel && primaryState!=D3D12_RESOURCE_STATE_GENERIC_READ) ||
           !input[0] || !input[1] || !input[2] || !input[3] || input[1]==input[2])throw std::invalid_argument("Invalid fixed meter inputs");
        auto& s=slots[index];
        // Check every new handle before replacing any outstanding descriptor.
        if(s.lastList.Get()!=cmd)requireSameDevice(cmd);
        if(s.inputs[0].Get()!=input[0])validate(input[0],DXGI_FORMAT_R16G16B16A16_FLOAT,96,64);
        if(s.inputs[1].Get()!=input[1])validate(input[1],DXGI_FORMAT_R11G11B10_FLOAT,0,0);
        const auto eye=input[1]->GetDesc();
        if(s.inputs[2].Get()!=input[2] || s.inputs[1].Get()!=input[1])validate(input[2],DXGI_FORMAT_R11G11B10_FLOAT,UINT(eye.Width),eye.Height);
        if(s.inputs[3].Get()!=input[3])validate(input[3],DXGI_FORMAT_R16_FLOAT,1,1);
        s.lastList=cmd;
        for(UINT i=0;i<input.size();i++)if(s.inputs[i].Get()!=input[i]){
            device->CreateShaderResourceView(input[i],nullptr,handle(s,i));s.inputs[i]=input[i];
        }
        const bool valid=std::isfinite(primaryFov) && primaryFov>=8 && primaryFov<=105 && std::isfinite(eyeFov) && eyeFov>=40 && eyeFov<=140 &&
                         std::isfinite(aspect) && aspect>0 && aspect<=8;
        constexpr float halfRadians=.008726646259971648f;
        const struct{float scale,aspect;UINT w,h,valid;} params{
            valid?std::tan(primaryFov*halfRadians)/std::tan(eyeFov*halfRadians):1.f,valid?aspect*eye.Height/float(eye.Width):1.f,
            UINT(eye.Width),eye.Height,valid?1u:0u};
        D3D12_RESOURCE_BARRIER begin[7],end[5];
        UINT changed=0;
        const unsigned legacy=legacyInputs(primaryState,sharedEyeLayout);
        for(UINT i=0;i<input.size();i++){
            if((legacy & (1u<<i))==0)continue;
            begin[changed]=transition(input[i],pixel,compute);
            end[changed]=transition(input[i],compute,pixel);
            ++changed;
        }
        for(UINT i=0;i<2;i++)begin[changed+i]=transition(reduced[i].Get(),compute,unordered);
        begin[changed+2]=transition(s.result.Get(),pixel,unordered);
        end[changed]=transition(s.result.Get(),unordered,pixel);
        cmd->ResourceBarrier(changed+3,begin);
        // The three UAV buffers are shared across slots on this single queue.
        // Order reads by the previous invocation against this invocation's writes.
        order(cmd,counts.Get());order(cmd,scores.Get());order(cmd,tiles.Get());
        cmd->SetComputeRootSignature(root.Get());ID3D12DescriptorHeap* heaps[]{s.heap.Get()};cmd->SetDescriptorHeaps(1,heaps);
        cmd->SetComputeRootDescriptorTable(0,s.heap->GetGPUDescriptorHandleForHeapStart());
        cmd->SetComputeRoot32BitConstants(1,5,&params,0);
        auto dispatch=[&](unsigned p,UINT x,UINT y){cmd->SetPipelineState(passes[p].Get());cmd->Dispatch(x,y,1);};
        dispatch(0,1,1);order(cmd,counts.Get());
        dispatch(1,24,18);
        D3D12_RESOURCE_BARRIER thumbs[]{transition(reduced[0].Get(),unordered,compute),transition(reduced[1].Get(),unordered,compute)};
        cmd->ResourceBarrier(2,thumbs);order(cmd,counts.Get());
        dispatch(2,60,45);order(cmd,scores.Get());
        dispatch(3,1,1);order(cmd,counts.Get());
        dispatch(4,60,1);order(cmd,tiles.Get());
        dispatch(5,1,1);
        cmd->ResourceBarrier(changed+1,end);
    }
};
FixedMeter::FixedMeter(ID3D12Device* d,unsigned slots):impl_(std::make_unique<Impl>(d,slots)){}
FixedMeter::~FixedMeter()=default;
void FixedMeter::record(ID3D12GraphicsCommandList* cmd,unsigned index,ID3D12Resource* primary,std::array<ID3D12Resource*,2> eyes,
                        ID3D12Resource* gain,float primaryFov,float eyeFov,float aspect,D3D12_RESOURCE_STATES primaryState,bool sharedEyeLayout){
    impl_->record(cmd,index,{primary,eyes[0],eyes[1],gain},primaryFov,eyeFov,aspect,primaryState,sharedEyeLayout);
}
ID3D12Resource* FixedMeter::output(unsigned index)const{return impl_->slots.at(index).result.Get();}
}
