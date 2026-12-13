// SPDX-License-Identifier: GPL-3.0-or-later
#include "blit.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <system_error>

namespace flvr::oxr {
namespace {
using Microsoft::WRL::ComPtr;
constexpr UINT maxImages=2;
constexpr std::array formats{DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB};

void check(HRESULT hr,const char* operation) {
    if(FAILED(hr)) throw std::system_error(static_cast<int>(hr),std::system_category(),operation);
}
constexpr char shader[]=R"(
Texture2D<float4> image : register(t0);
SamplerState linearClamp : register(s0);
cbuffer Bounds : register(b0) { float4 uvBounds; uint decodeUnorm; }
struct Vertex { float4 pos:SV_Position; float2 uv:TEXCOORD0; };
Vertex vs(uint i:SV_VertexID) {
    float2 p=float2((i<<1)&2,i&2);
    Vertex v; v.pos=float4(2*p.x-1,1-2*p.y,0,1); v.uv=p; return v;
}
float4 linearTexel(int2 loc,int2 size) {
    float4 v=image.Load(int3(clamp(loc,0,size-1),0));
    float3 high=pow((v.rgb+0.055)/1.055,2.4);
    v.rgb=float3(v.r<=0.04045?v.r/12.92:high.r,
                 v.g<=0.04045?v.g/12.92:high.g,
                 v.b<=0.04045?v.b/12.92:high.b);
    return v;
}
float4 ps(Vertex v):SV_Target {
    float2 uv=lerp(uvBounds.xy,uvBounds.zw,v.uv);
    if (!decodeUnorm) return image.SampleLevel(linearClamp,uv,0);
    // A typed UNORM input cannot portably be reinterpreted as an sRGB SRV.
    // Decode before bilinear interpolation, including when resizing a menu.
    uint w,h; image.GetDimensions(w,h); int2 size=int2(w,h);
    float2 p=uv*size-0.5; int2 base=(int2)floor(p); float2 f=frac(p);
    return lerp(lerp(linearTexel(base,size),linearTexel(base+int2(1,0),size),f.x),
                lerp(linearTexel(base+int2(0,1),size),linearTexel(base+1,size),f.x),f.y);
}
)";
ComPtr<ID3DBlob> compile(const char* entry,const char* target) {
    ComPtr<ID3DBlob> code,errors;
    auto hr=D3DCompile(shader,sizeof(shader)-1,"OpenXR blit",nullptr,nullptr,entry,target,
                       D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    if(FAILED(hr)&&errors)throw std::runtime_error(std::string(static_cast<char*>(errors->GetBufferPointer()),errors->GetBufferSize()));
    check(hr,"Compile OpenXR blit shader");
    return code;
}
struct Bytecode {
    ComPtr<ID3DBlob> vertex=compile("vs","vs_5_0"), pixel=compile("ps","ps_5_0");
};
ComPtr<ID3D12DescriptorHeap> heap(ID3D12Device* d,D3D12_DESCRIPTOR_HEAP_TYPE type,bool visible,UINT count=maxImages) {
    D3D12_DESCRIPTOR_HEAP_DESC desc{type,count,visible?D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE:D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
    ComPtr<ID3D12DescriptorHeap> out;
    check(d->CreateDescriptorHeap(&desc,IID_PPV_ARGS(&out)),"Create OpenXR blit descriptors");
    return out;
}
ComPtr<IUnknown> identity(IUnknown* obj) {
    ComPtr<IUnknown> result;
    check(obj->QueryInterface(IID_PPV_ARGS(&result)),"Query D3D12 identity");
    return result;
}
bool targetCompatible(DXGI_FORMAT resource,DXGI_FORMAT view) {
    if(resource==view)return true;
    return (resource==DXGI_FORMAT_R16G16B16A16_TYPELESS&&view==formats[0])||
           (resource==DXGI_FORMAT_R8G8B8A8_TYPELESS&&view==formats[1])||
           (resource==DXGI_FORMAT_B8G8R8A8_TYPELESS&&view==formats[2]);
}
struct Input { DXGI_FORMAT view; bool decode; };
Input inputFormat(DXGI_FORMAT f,bool sdr) {
    if(!sdr) {
        if(f==DXGI_FORMAT_R16G16B16A16_FLOAT||f==DXGI_FORMAT_R16G16B16A16_TYPELESS)return {formats[0],false};
    } else {
        if(f==DXGI_FORMAT_R8G8B8A8_UNORM||f==DXGI_FORMAT_B8G8R8A8_UNORM)return {f,true};
        if(f==DXGI_FORMAT_R8G8B8A8_TYPELESS||f==formats[1])return {formats[1],false};
        if(f==DXGI_FORMAT_B8G8R8A8_TYPELESS||f==formats[2])return {formats[2],false};
    }
    throw std::invalid_argument("Unexpected source format for OpenXR blit");
}
void transitionSdr(ID3D12GraphicsCommandList* list,ID3D12Resource* source,bool begin) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={source,0,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
    if(!begin)std::swap(b.Transition.StateBefore,b.Transition.StateAfter);
    list->ResourceBarrier(1,&b);
}
struct Slot {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12DescriptorHeap> srv,rtv;
    std::array<ComPtr<ID3D12Resource>,maxImages> sources,targets;
    std::array<ComPtr<ID3D12DescriptorHeap>,maxImages> targetHeaps;
    ComPtr<ID3D12Fence> producerFence;
    uint64_t completion{};
};
struct TargetInfo { unsigned pso; UINT w,h; };
void writeRtv(ID3D12Device* device,ID3D12Resource* resource,DXGI_FORMAT format,D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
    D3D12_RENDER_TARGET_VIEW_DESC target{};
    target.Format=format;target.ViewDimension=D3D12_RTV_DIMENSION_TEXTURE2D;
    device->CreateRenderTargetView(resource,&target,rtv);
}
}
struct Blitter::Impl {
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Device> device;
    ComPtr<IUnknown> deviceIdentity;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> root;
    std::array<ComPtr<ID3D12PipelineState>,formats.size()> pipelines;
    std::array<Slot,3> slots;
    UINT srvStride{},rtvStride{};
    uint64_t serial{};
    bool unfenced=false;

    explicit Impl(ID3D12CommandQueue* input):queue(input) {
        if(!queue||queue->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT)throw std::invalid_argument("OpenXR blit requires a DIRECT queue");
        check(queue->GetDevice(IID_PPV_ARGS(&device)),"Get OpenXR blit device");
        deviceIdentity=identity(device.Get());
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"Create OpenXR blit fence");
        srvStride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        rtvStride=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,0,0,0};
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[0].DescriptorTable={1,&range};params[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants={0,0,5};params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter=D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.MaxAnisotropy=1;sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        sampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC signature{2,params,1,&sampler,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> bytes,errors;
        check(D3D12SerializeRootSignature(&signature,D3D_ROOT_SIGNATURE_VERSION_1,&bytes,&errors),"Serialize OpenXR blit signature");
        check(device->CreateRootSignature(0,bytes->GetBufferPointer(),bytes->GetBufferSize(),IID_PPV_ARGS(&root)),"Create OpenXR blit signature");
        static const Bytecode shaders;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature=root.Get();desc.VS={shaders.vertex->GetBufferPointer(),shaders.vertex->GetBufferSize()};
        desc.PS={shaders.pixel->GetBufferPointer(),shaders.pixel->GetBufferSize()};
        desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;desc.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable=TRUE;
        auto& rt=desc.BlendState.RenderTarget[0];
        rt.SrcBlend=rt.SrcBlendAlpha=D3D12_BLEND_ONE;rt.DestBlend=rt.DestBlendAlpha=D3D12_BLEND_ZERO;
        rt.BlendOp=rt.BlendOpAlpha=D3D12_BLEND_OP_ADD;rt.LogicOp=D3D12_LOGIC_OP_NOOP;rt.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;desc.SampleMask=UINT_MAX;desc.SampleDesc={1,0};
        desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;desc.NumRenderTargets=1;
        for(size_t i=0;i<formats.size();i++) {
            desc.RTVFormats[0]=formats[i];
            check(device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&pipelines[i])),"Create OpenXR blit pipeline");
        }
        for(auto& slot:slots) {
            check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&slot.allocator)),"Create OpenXR allocator");
            check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,slot.allocator.Get(),nullptr,IID_PPV_ARGS(&slot.list)),"Create OpenXR command list");
            check(slot.list->Close(),"Close initial OpenXR command list");
            slot.srv=heap(device.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,true);
        }
    }
    D3D12_RESOURCE_DESC texture(ID3D12Resource* resource) const {
        if(!resource)throw std::invalid_argument("Missing OpenXR blit texture");
        ComPtr<ID3D12Device> parent;
        check(resource->GetDevice(IID_PPV_ARGS(&parent)),"Get OpenXR texture device");
        if(identity(parent.Get()).Get()!=deviceIdentity.Get())throw std::invalid_argument("OpenXR texture is on another device");
        auto d=resource->GetDesc();
        if(d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||!d.Width||!d.Height||d.DepthOrArraySize!=1||
           d.MipLevels!=1||d.SampleDesc.Count!=1)throw std::invalid_argument("Expected single-sample 2D OpenXR texture");
        return d;
    }
    TargetInfo targetInfo(ID3D12Resource* resource,DXGI_FORMAT format) const {
        const auto dst=texture(resource);
        const auto type=std::find(formats.begin(),formats.end(),format);
        if(type==formats.end()||!targetCompatible(dst.Format,format)||!(dst.Flags&D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET))
            throw std::invalid_argument("Incompatible OpenXR render target");
        return {unsigned(type-formats.begin()),UINT(dst.Width),dst.Height};
    }
    void render(std::span<const Blit> images,ProducerPoint producer) {
        if(images.empty()||images.size()>maxImages)throw std::invalid_argument("Expected one or two OpenXR blit images");
        if(bool(producer.fence)!=(producer.value!=0)||producer.value==UINT64_MAX)
            throw std::invalid_argument("Invalid OpenXR producer fence point");
        if(unfenced)throw std::runtime_error("Prior OpenXR blit has no completion fence");
        const auto complete=fence->GetCompletedValue();
        if(complete==UINT64_MAX)throw std::runtime_error("OpenXR blit device removed");
        auto it=std::find_if(slots.begin(),slots.end(),[&](const Slot& slot){return slot.completion<=complete;});
        if(it==slots.end())throw BlitBusy{};
        auto& slot=*it;
        struct Draw { Input input; TargetInfo target; };
        std::array<Draw,maxImages> draws{};
        for(size_t i=0;i<images.size();i++) {
            const auto& b=images[i];
            if(!(b.u0>=0&&b.v0>=0&&b.u1<=1&&b.v1<=1&&b.u1>b.u0&&b.v1>b.v0))throw std::invalid_argument("Invalid OpenXR UV bounds");
            for(size_t j=0;j<images.size();j++)
                if(b.target==images[j].source||(j!=i&&b.target==images[j].target))throw std::invalid_argument("Aliased OpenXR blit targets");
            const auto src=texture(b.source);
            if(src.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)throw std::invalid_argument("Unusable OpenXR source");
            draws[i].input=inputFormat(src.Format,b.sdr);
            if(const auto* t=b.prepared){
                if(t->device_.Get()!=deviceIdentity.Get()||t->resource()!=b.target||t->format_!=b.targetFormat)
                    throw std::invalid_argument("OpenXR prepared target mismatch");
                draws[i].target={t->pipeline_,t->width_,t->height_};
            }else{
                draws[i].target=targetInfo(b.target,b.targetFormat);
                if(!slot.rtv)slot.rtv=heap(device.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_RTV,false);
            }
        }
        check(slot.allocator->Reset(),"Reset OpenXR allocator");
        check(slot.list->Reset(slot.allocator.Get(),nullptr),"Reset OpenXR command list");
        slot.sources={};slot.targets={};slot.targetHeaps={};
        auto* list=slot.list.Get();auto* descriptorHeap=slot.srv.Get();
        list->SetDescriptorHeaps(1,&descriptorHeap);list->SetGraphicsRootSignature(root.Get());
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        auto srv=slot.srv->GetCPUDescriptorHandleForHeapStart();auto table=slot.srv->GetGPUDescriptorHandleForHeapStart();
        for(size_t i=0;i<images.size();i++) {
            const auto& b=images[i];const auto& d=draws[i];
            slot.sources[i]=b.source;slot.targets[i]=b.target;
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format=d.input.view;view.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;view.Texture2D.MipLevels=1;
            view.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;device->CreateShaderResourceView(b.source,&view,srv);
            D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
            if(b.prepared){
                slot.targetHeaps[i]=b.prepared->heap_;
                rtv=b.prepared->rtv_;
            }else{
                rtv=slot.rtv->GetCPUDescriptorHandleForHeapStart();
                rtv.ptr+=i*rtvStride;
                writeRtv(device.Get(),b.target,b.targetFormat,rtv);
            }
            if(b.sdr)transitionSdr(list,b.source,true);
            const auto& t=d.target;
            const D3D12_VIEWPORT vp{0,0,float(t.w),float(t.h),0,1};const D3D12_RECT rect{0,0,LONG(t.w),LONG(t.h)};
            list->RSSetViewports(1,&vp);list->RSSetScissorRects(1,&rect);list->SetPipelineState(pipelines[t.pso].Get());
            list->OMSetRenderTargets(1,&rtv,FALSE,nullptr);list->SetGraphicsRootDescriptorTable(0,table);
            const float bounds[]{b.u0,b.v0,b.u1,b.v1};
            list->SetGraphicsRoot32BitConstants(1,4,bounds,0);list->SetGraphicsRoot32BitConstant(1,d.input.decode,4);
            list->DrawInstanced(3,1,0,0);
            if(b.sdr)transitionSdr(list,b.source,false);
            srv.ptr+=srvStride;table.ptr+=srvStride;
        }
        check(list->Close(),"Close OpenXR blit list");
        // The XR queue also serves the game's desktop. Only put a dependency on
        // that queue once both swapchain images are ready and this list can run.
        slot.producerFence=producer.fence;
        if(producer.fence)check(queue->Wait(producer.fence,producer.value),"OpenXR wait for stereo");
        ID3D12CommandList* submit=list;queue->ExecuteCommandLists(1,&submit);
        unfenced=true;slot.completion=++serial;
        check(queue->Signal(fence.Get(),serial),"Signal OpenXR blit fence");
        unfenced=false;
    }
    void drain() {
        if(unfenced){check(queue->Signal(fence.Get(),serial),"Recover OpenXR blit fence");unfenced=false;}
        if(fence->GetCompletedValue()<serial)check(fence->SetEventOnCompletion(serial,nullptr),"Drain OpenXR blits");
        check(device->GetDeviceRemovedReason(),"OpenXR blit device");
        for(auto& s:slots){s.sources={};s.targets={};s.targetHeaps={};s.producerFence.Reset();}
    }
};
Blitter::Blitter(ID3D12CommandQueue* q):impl_(std::make_unique<Impl>(q)) {}
Blitter::~Blitter() {
    try{impl_->drain();}
    catch(...) {
        // If the queue is still live but cannot deliver a fence, retaining these
        // objects avoids releasing descriptors or resources under an executing GPU.
        if(SUCCEEDED(impl_->device->GetDeviceRemovedReason()))(void)impl_.release();
    }
}
bool Blitter::available() const{
    auto complete=impl_->fence->GetCompletedValue();
    if(impl_->unfenced||complete==UINT64_MAX)throw std::runtime_error("OpenXR blit fence unavailable");
    return std::any_of(impl_->slots.begin(),impl_->slots.end(),[&](const Slot& s){return s.completion<=complete;});
}
std::vector<BlitTarget> Blitter::prepare_targets(std::span<ID3D12Resource* const> images,DXGI_FORMAT format) const {
    if(images.empty()||images.size()>64)throw std::invalid_argument("Invalid OpenXR swapchain image count");
    auto& p=*impl_;
    auto views=heap(p.device.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_RTV,false,UINT(images.size()));
    auto handle=views->GetCPUDescriptorHandleForHeapStart();
    std::vector<BlitTarget> result;
    result.reserve(images.size());
    for(auto* image:images){
        const auto info=p.targetInfo(image,format);
        auto& t=result.emplace_back();
        t.image_=image;t.heap_=views;t.device_=p.deviceIdentity;t.rtv_=handle;t.format_=format;
        t.pipeline_=info.pso;t.width_=info.w;t.height_=info.h;
        writeRtv(p.device.Get(),image,format,handle);
        handle.ptr+=p.rtvStride;
    }
    return result;
}
void Blitter::render(std::span<const Blit> frames,ProducerPoint producer){impl_->render(frames,producer);}
void Blitter::drain(){impl_->drain();}
}
