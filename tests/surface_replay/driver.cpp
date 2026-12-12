// SPDX-License-Identifier: GPL-3.0-or-later
#include "driver.hpp"
#include <windows.h>
#include <dxgi1_6.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <system_error>
#include <cstring>
#include <format>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>
namespace {
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
void check(HRESULT hr,const char* op) {
    if(FAILED(hr))throw std::runtime_error(std::format("{}: 0x{:08x}",op,unsigned(hr)));
}
struct Size { UINT w{},h{}; };
struct Dimensions { Size primary,eye; };
Dimensions dimensions(const fs::path& file) {
    Dimensions s{};
    std::ifstream f(file);
    if(!(f>>s.primary.w>>s.primary.h>>s.eye.w>>s.eye.h)||!(f>>std::ws).eof())
        throw std::runtime_error("size.txt must contain exactly four decimal dimensions");
    for(auto t:{s.primary,s.eye}) if(!t.w||!t.h||t.w>16384||t.h>16384)
        throw std::invalid_argument("texture extents must be 1..16384");
    return s;
}
struct Resource {
    Size size;DXGI_FORMAT format{};UINT bpp{};
    ComPtr<ID3D12Resource> texture,staging;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT64 bytes{};
};
ComPtr<ID3D12Resource> allocate(ID3D12Device* dev,D3D12_HEAP_TYPE type,D3D12_RESOURCE_DESC d,D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES hp{};hp.Type=type;hp.VisibleNodeMask=hp.CreationNodeMask=1;
    ComPtr<ID3D12Resource> r;
    check(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&r)),"GPU allocation");
    return r;
}
ComPtr<ID3D12Resource> buffer(ID3D12Device* dev,D3D12_HEAP_TYPE heap,UINT64 n) {
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=n;d.Height=1;
    d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return allocate(dev,heap,d,heap==D3D12_HEAP_TYPE_UPLOAD?D3D12_RESOURCE_STATE_GENERIC_READ:D3D12_RESOURCE_STATE_COPY_DEST);
}
Resource make(ID3D12Device* dev,Size size,DXGI_FORMAT fmt,bool output) {
    Resource r{size,fmt,fmt==DXGI_FORMAT_R16G16B16A16_FLOAT?8u:4u};
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=size.w;d.Height=size.h;
    d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Format=fmt;
    if(output)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    r.texture=allocate(dev,D3D12_HEAP_TYPE_DEFAULT,d,output?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_COPY_DEST);
    UINT rows{};UINT64 rowBytes{};
    dev->GetCopyableFootprints(&d,0,1,0,&r.fp,&rows,&rowBytes,&r.bytes);
    if(rows!=size.h||rowBytes!=UINT64(size.w)*r.bpp||r.fp.Footprint.RowPitch<rowBytes)
        throw std::runtime_error("unexpected D3D footprint");
    r.staging=buffer(dev,output?D3D12_HEAP_TYPE_READBACK:D3D12_HEAP_TYPE_UPLOAD,r.bytes);
    return r;
}
void upload(Resource& r,const fs::path& file) {
    const size_t row=size_t(r.size.w)*r.bpp;
    if(fs::file_size(file)!=row*r.size.h)throw std::runtime_error("unexpected byte length: "+file.string());
    std::ifstream f(file,std::ios::binary);f.exceptions(std::ios::failbit|std::ios::badbit);
    D3D12_RANGE none{};void* p{};
    check(r.staging->Map(0,&none,&p),"map upload");
    try{for(UINT y=0;y<r.size.h;++y)f.read(static_cast<char*>(p)+r.fp.Offset+size_t(y)*r.fp.Footprint.RowPitch,row);}
    catch(...){r.staging->Unmap(0,nullptr);throw;}
    r.staging->Unmap(0,nullptr);
}
void save(Resource& r,const fs::path& file) {
    const size_t row=size_t(r.size.w)*r.bpp;
    std::ofstream f(file,std::ios::binary);f.exceptions(std::ios::failbit|std::ios::badbit);
    D3D12_RANGE read{0,size_t(r.bytes)},none{};void* p{};
    check(r.staging->Map(0,&read,&p),"map completed result");
    try{for(UINT y=0;y<r.size.h;++y)f.write(static_cast<char*>(p)+r.fp.Offset+size_t(y)*r.fp.Footprint.RowPitch,row);}
    catch(...){r.staging->Unmap(0,&none);throw;}
    r.staging->Unmap(0,&none);f.close();
}
void transition(ID3D12GraphicsCommandList* list,ID3D12Resource* r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER bar{};bar.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;bar.Transition={r,0,a,b};list->ResourceBarrier(1,&bar);
}
void copy(ID3D12GraphicsCommandList* list,Resource& r,bool output) {
    D3D12_TEXTURE_COPY_LOCATION tex{},buf{};tex.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;tex.pResource=r.texture.Get();
    buf.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;buf.pResource=r.staging.Get();buf.PlacedFootprint=r.fp;
    if(output){transition(list,r.texture.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
        list->CopyTextureRegion(&buf,0,0,0,&tex,nullptr);}
    else{list->CopyTextureRegion(&tex,0,0,0,&buf,nullptr);
        transition(list,r.texture.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);}
}
ComPtr<IDXGIAdapter1> adapter(bool hardware) {
    ComPtr<IDXGIFactory6> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI factory");
    ComPtr<IDXGIAdapter1> a;
    if(!hardware)check(factory->EnumWarpAdapter(IID_PPV_ARGS(&a)),"EnumWarpAdapter");
    else for(UINT i=0;;++i){
        auto hr=factory->EnumAdapterByGpuPreference(i,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,IID_PPV_ARGS(&a));
        if(hr==DXGI_ERROR_NOT_FOUND)throw std::runtime_error("no D3D12 hardware adapter");
        check(hr,"hardware adapter enumeration");DXGI_ADAPTER_DESC1 d{};check(a->GetDesc1(&d),"adapter description");
        if(!(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)&&SUCCEEDED(D3D12CreateDevice(a.Get(),D3D_FEATURE_LEVEL_11_0,__uuidof(ID3D12Device),nullptr)))break;
        a.Reset();
    }
    return a;
}
}
ScratchDirectory::ScratchDirectory(const fs::path& parent) {
    static std::atomic_uint counter{};
    if(!parent.empty())fs::create_directories(parent);
    for(unsigned attempt=0;attempt<64;++attempt) {
        auto candidate=parent/std::format(".replay-{}-{}-{}.tmp",GetCurrentProcessId(),GetTickCount64(),++counter);
        if(fs::create_directory(candidate)){child=std::move(candidate);return;}
    }
    throw std::runtime_error("could not reserve scratch directory");
}
ScratchDirectory::~ScratchDirectory() {
    std::error_code ignored;
    if(!child.empty())fs::remove_all(child,ignored);
}
void ScratchDirectory::publish(const fs::path& destination) {
    // The destination and scratch folder are siblings. No replace flag.
    if(!MoveFileExW(child.c_str(),destination.c_str(),0))
        throw std::system_error(GetLastError(),std::system_category(),"publish complete result");
    child.clear();
}

struct SurfaceKernel::Impl {
    DXGI_ADAPTER_DESC1 description{};
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12RootSignature> signature;
    ComPtr<ID3D12PipelineState> pipeline;
};
SurfaceKernel::SurfaceKernel(const fs::path& shader,bool hardware):impl(std::make_unique<Impl>()) {
    ComPtr<ID3DBlob> cs,errors;const auto hr=D3DCompileFromFile(shader.c_str(),nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,
            "main","cs_5_1",D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_WARNINGS_ARE_ERRORS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&cs,&errors);
    if(errors)std::cerr.write(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize());
    check(hr,"compile cs_5_1 main");
    auto a=adapter(hardware);auto& ad=impl->description;check(a->GetDesc1(&ad),"adapter description");
    if(bool(ad.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)==hardware)throw std::runtime_error("unexpected software/hardware adapter");
    auto& dev=impl->device;check(D3D12CreateDevice(a.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)),"D3D12 device");
    const auto id=dev->GetAdapterLuid();if(id.LowPart!=ad.AdapterLuid.LowPart||id.HighPart!=ad.AdapterLuid.HighPart)
        throw std::runtime_error("D3D12 adapter LUID mismatch");
    auto& q=impl->queue;D3D12_COMMAND_QUEUE_DESC qd{};qd.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
    check(dev->CreateCommandQueue(&qd,IID_PPV_ARGS(&q)),"direct queue");
    D3D12_DESCRIPTOR_RANGE ranges[]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,6,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,3,0,0,6}};
    D3D12_ROOT_PARAMETER rootParams[2]{};rootParams[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParams[0].Descriptor={0,0};rootParams[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rootParams[1].DescriptorTable={2,ranges};
    D3D12_ROOT_SIGNATURE_DESC rd{2,rootParams,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ComPtr<ID3DBlob> serialized;check(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&serialized,nullptr),"serialize root signature");
    auto& root=impl->signature;check(dev->CreateRootSignature(0,serialized->GetBufferPointer(),serialized->GetBufferSize(),IID_PPV_ARGS(&root)),"root signature");
    D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};pd.pRootSignature=root.Get();pd.CS={cs->GetBufferPointer(),cs->GetBufferSize()};
    check(dev->CreateComputePipelineState(&pd,IID_PPV_ARGS(&impl->pipeline)),"compute pipeline");
}
SurfaceKernel::~SurfaceKernel()=default;
void SurfaceKernel::dispatch(const fs::path& input,const fs::path& output) {
    if(!output.has_filename()||fs::exists(output))throw std::invalid_argument("choose a new output directory");
    const auto dims=dimensions(input/"size.txt");
    const auto cn=fs::file_size(input/"constants.bin");
    if(cn!=480)throw std::runtime_error("expected 480 bytes of shader constants");
    std::array<unsigned char,512> constants{};
    std::ifstream cf(input/"constants.bin",std::ios::binary);cf.exceptions(std::ios::failbit|std::ios::badbit);
    cf.read(reinterpret_cast<char*>(constants.data()),cn);
    const UINT expected[]{dims.primary.w,dims.primary.h,dims.eye.w,dims.eye.h};
    if(std::memcmp(constants.data(),expected,sizeof(expected)))
        throw std::runtime_error("dimensions in constants.bin must agree with size.txt");
    constexpr std::array src{"main.raw","left.rgba16f","right.rgba16f","main.f32","left.f32","right.f32"};
    for(unsigned i=0;i<src.size();++i){
        const auto size=(i==0||i==3)?dims.primary:dims.eye;
        const UINT64 row=UINT64(size.w)*((i==1||i==2)?8:4);
        const auto file=input/src[i];
        if(fs::file_size(file)!=row*size.h)throw std::runtime_error("unexpected byte length: "+file.string());
    }
    auto& dev=impl->device;auto& q=impl->queue;auto& root=impl->signature;auto& pso=impl->pipeline;
    ComPtr<ID3D12CommandAllocator> alloc;check(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)),"allocator");
    ComPtr<ID3D12GraphicsCommandList> list;check(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&list)),"command list");
    D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.NumDescriptors=9;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    ComPtr<ID3D12DescriptorHeap> heap;check(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap)),"descriptor heap");
    auto handle=heap->GetCPUDescriptorHandleForHeapStart();const auto step=dev->GetDescriptorHandleIncrementSize(hd.Type);
    constexpr std::array dst{"left.rgba16f","right.rgba16f","flags.u32"};
    std::array<Resource,9> textures{};
    for(unsigned i=0;i<9;++i){
        const auto fmt=i==0?DXGI_FORMAT_R8G8B8A8_UNORM:i==8?DXGI_FORMAT_R32_UINT:
                       i>=3&&i<=5?DXGI_FORMAT_R32_FLOAT:DXGI_FORMAT_R16G16B16A16_FLOAT;
        auto& r=textures[i];r=make(dev.Get(),i==0||i==3?dims.primary:dims.eye,fmt,i>=6);
        if(i<6){upload(r,input/src[i]);dev->CreateShaderResourceView(r.texture.Get(),nullptr,handle);copy(list.Get(),r,false);}
        else dev->CreateUnorderedAccessView(r.texture.Get(),nullptr,nullptr,handle);
        handle.ptr+=step;
    }
    auto cb=buffer(dev.Get(),D3D12_HEAP_TYPE_UPLOAD,constants.size());
    void* mem{};D3D12_RANGE none{};check(cb->Map(0,&none,&mem),"constant upload");std::memcpy(mem,constants.data(),constants.size());cb->Unmap(0,nullptr);
    ID3D12DescriptorHeap* heaps[]{heap.Get()};list->SetDescriptorHeaps(1,heaps);list->SetPipelineState(pso.Get());list->SetComputeRootSignature(root.Get());
    list->SetComputeRootConstantBufferView(0,cb->GetGPUVirtualAddress());list->SetComputeRootDescriptorTable(1,heap->GetGPUDescriptorHandleForHeapStart());
    list->Dispatch((dims.eye.w+7)/8,(dims.eye.h+7)/8,1);
    for(unsigned i=6;i<9;++i)copy(list.Get(),textures[i],true);
    check(list->Close(),"close list");ComPtr<ID3D12Fence> fence;check(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"completion fence");
    ID3D12CommandList* cmd[]{list.Get()};q->ExecuteCommandLists(1,cmd);check(q->Signal(fence.Get(),1),"signal");
    check(fence->SetEventOnCompletion(1,nullptr),"wait for result");check(dev->GetDeviceRemovedReason(),"device health");
    ScratchDirectory staging(output.parent_path());
    for(unsigned i=0;i<3;++i)save(textures[i+6],staging.path()/dst[i]);
    staging.publish(output);
    std::wcout<<impl->description.Description
              <<std::format(L"  primary={}x{} eyes={}x{}\n",dims.primary.w,dims.primary.h,dims.eye.w,dims.eye.h);
}
void dispatch_surface(const fs::path& shader,const fs::path& input,const fs::path& output,bool hardware) {
    SurfaceKernel kernel(shader,hardware);kernel.dispatch(input,output);
}
