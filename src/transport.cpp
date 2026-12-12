#include "transport.hpp"
#include <array>
#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>
#include <utility>
#include <objbase.h>

namespace flvr::theatre {
namespace {
constexpr unsigned count=3;
void check(HRESULT hr,const char* operation) {
    if(FAILED(hr)) throw std::runtime_error(std::format("{} failed (0x{:08X})",operation,static_cast<unsigned>(hr)));
}
struct Handle {
    HANDLE p{};
    Handle()=default;
    explicit Handle(HANDLE h):p(h){}
    Handle(const Handle&)=delete;
    ~Handle(){if(p)CloseHandle(p);}
};
struct alignas(64) Header {
    volatile LONG state,claimed;
    DWORD version,pid,width,height,format;
    LUID adapter;
    alignas(8) volatile LONG64 slots[count];
};
struct Mapping {
    Handle handle;
    Header* data{};
    ~Mapping(){if(data)UnmapViewOfFile(data);}
    void open(const std::wstring& name,bool create) {
        if(create){
            SetLastError(0);
            handle.p=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Header),name.c_str());
            if(handle.p && GetLastError()==ERROR_ALREADY_EXISTS) throw std::runtime_error("Generation already exists");
        }else handle.p=OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,name.c_str());
        if(!handle.p) check(HRESULT_FROM_WIN32(GetLastError()),"open control");
        data=static_cast<Header*>(MapViewOfFile(handle.p,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(Header)));
        if(!data)check(HRESULT_FROM_WIN32(GetLastError()),"map control");
    }
};
std::wstring prefix(const Endpoint& e){
    GUID g{};
    if(!e.producerPid || e.generation.size()!=38 || FAILED(CLSIDFromString(e.generation.c_str(),&g)))
        throw std::invalid_argument("Invalid producer endpoint");
    return std::format(L"Local\\FirstLightVR-Theatre-{}-{}-",e.producerPid,e.generation);
}
bool same(IUnknown* a,IUnknown* b){
    if(!a||!b)return false;
    ComPtr<IUnknown> x,y;check(a->QueryInterface(IID_PPV_ARGS(&x)),"ID A");check(b->QueryInterface(IID_PPV_ARGS(&y)),"ID B");
    return x.Get()==y.Get();
}
DXGI_FORMAT sdr(DXGI_FORMAT f){
    switch(f){
    case DXGI_FORMAT_R8G8B8A8_UNORM:case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_UNORM:case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
    default:return DXGI_FORMAT_UNKNOWN;
    }
}
D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER br{};br.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    br.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a,b};return br;
}
uint64_t read(volatile LONG64* p){return static_cast<uint64_t>(InterlockedCompareExchange64(p,0,0));}
LONG state(Header* h){return InterlockedCompareExchange(&h->state,0,0);}
}
Endpoint new_endpoint(){
    GUID id{};check(CoCreateGuid(&id),"generation GUID");wchar_t name[40]{};
    if(!StringFromGUID2(id,name,40))throw std::runtime_error("GUID conversion");
    return {GetCurrentProcessId(),name};
}
struct Producer::Impl {
    struct Slot{
        ComPtr<ID3D12Resource> shared,source;
        ComPtr<ID3D12CommandAllocator> alloc;
        ComPtr<ID3D12GraphicsCommandList> list;
        Handle exported;
        uint64_t serial{};
    };
    Mapping mapping;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Fence> ready,done;
    Handle readyHandle,doneHandle,event;
    std::array<Slot,count> slots;
    uint64_t last{};
    bool stopped{};
    Impl(const Endpoint& ep,ID3D12CommandQueue* q,UINT w,UINT h,DXGI_FORMAT f):queue(q){
        if(ep.producerPid!=GetCurrentProcessId() || !q || q->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT ||
           !w || !h || w>16384 || h>16384 || sdr(f)==DXGI_FORMAT_UNKNOWN)throw std::invalid_argument("Unsupported primary target");
        const auto n=prefix(ep);mapping.open(n+L"control",true);
        check(q->GetDevice(IID_PPV_ARGS(&device)),"producer device");
        auto* head=mapping.data;
        head->version=1;head->pid=ep.producerPid;head->width=w;head->height=h;head->format=sdr(f);head->adapter=device->GetAdapterLuid();
        check(device->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(&ready)),"ready fence");
        check(device->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(&done)),"done fence");
        check(device->CreateSharedHandle(ready.Get(),nullptr,GENERIC_ALL,(n+L"ready").c_str(),&readyHandle.p),"publish ready");
        check(device->CreateSharedHandle(done.Get(),nullptr,GENERIC_ALL,(n+L"done").c_str(),&doneHandle.p),"publish done");
        event.p=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!event.p)check(HRESULT_FROM_WIN32(GetLastError()),"retirement event");
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=w;d.Height=h;
        d.DepthOrArraySize=1;d.MipLevels=1;d.Format=sdr(f);d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        d.Flags=D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS|D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        for(unsigned i=0;i<count;++i){auto& s=slots[i];
            check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_SHARED,&d,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&s.shared)),"shared primary copy");
            check(device->CreateSharedHandle(s.shared.Get(),nullptr,GENERIC_ALL,(n+std::to_wstring(i)).c_str(),&s.exported.p),"publish color");
            check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&s.alloc)),"slot allocator");
            check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,s.alloc.Get(),nullptr,IID_PPV_ARGS(&s.list)),"slot list");
            check(s.list->Close(),"close empty list");
        }
        InterlockedExchange(&head->state,1);
    }
    void retire(){
        if(stopped)return;
        InterlockedExchange(&mapping.data->state,2);
        if(last && ready->GetCompletedValue()<last){
            check(ready->SetEventOnCompletion(last,event.p),"wait for own queue copies");
            if(WaitForSingleObject(event.p,INFINITE)!=WAIT_OBJECT_0)throw std::runtime_error("retirement wait");
        }
        for(auto& s:slots)s.source.Reset();
        stopped=true;
    }
};
Producer::Producer(Endpoint e,ID3D12CommandQueue* q,UINT w,UINT h,DXGI_FORMAT f):impl(std::make_unique<Impl>(e,q,w,h,f)){}
Producer::~Producer(){try{retire();}catch(...){}}
void Producer::retire(){impl->retire();}
void Producer::deactivate(){InterlockedExchange(&impl->mapping.data->state,2);}
bool Producer::drained()const{return impl->ready->GetCompletedValue()>=impl->last;}
bool Producer::offer_present(IDXGISwapChain3* swap,DXGI_COLOR_SPACE_TYPE activeSpace,uint64_t serial){
    if(!swap||activeSpace!=DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709)return false;
    HWND hwnd{};DWORD owner{};
    if(FAILED(swap->GetHwnd(&hwnd))||!hwnd||!GetWindowThreadProcessId(hwnd,&owner)||owner!=GetCurrentProcessId())return false;
    ComPtr<ID3D12Resource> image;check(swap->GetBuffer(swap->GetCurrentBackBufferIndex(),IID_PPV_ARGS(&image)),"current present buffer");
    // DXGI and the SDK keep the current image through Present. The SDK signals
    // its own fence on this exact queue in PostPresent and waits before ResizeBuffers.
    // Holding our own backbuffer AddRef past this callback would prevent resizing.
    return copy(image.Get(),serial,false);
}
bool Producer::offer(ID3D12Resource* src,uint64_t serial){
    return copy(src,serial,true);
}
bool Producer::copy(ID3D12Resource* src,uint64_t serial,bool retainSource){
    auto& p=*impl;auto* h=p.mapping.data;
    if(!src||p.stopped||state(h)!=1||!serial||serial>INT64_MAX||serial<=p.last)return false;
    const auto d=src->GetDesc();
    if(d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||d.Width!=h->width||d.Height!=h->height||
       UINT(sdr(d.Format))!=h->format||d.MipLevels!=1||d.DepthOrArraySize!=1||d.SampleDesc.Count!=1)return false;
    ComPtr<ID3D12Device> sourceDevice;check(src->GetDevice(IID_PPV_ARGS(&sourceDevice)),"source device");
    if(!same(p.device.Get(),sourceDevice.Get()))return false;
    const uint64_t copied=p.ready->GetCompletedValue(),released=p.done->GetCompletedValue();
    if(copied==UINT64_MAX||released==UINT64_MAX)throw std::runtime_error("producer device removed");
    for(auto& s:p.slots)if(s.serial<=copied)s.source.Reset();
    for(unsigned i=0;i<count;++i){auto& s=p.slots[i];
        if(s.serial>released||s.serial>copied)continue;
        check(s.alloc->Reset(),"reset slot");check(s.list->Reset(s.alloc.Get(),nullptr),"reset list");
        D3D12_RESOURCE_BARRIER b[]{transition(src,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_SOURCE),
                    transition(s.shared.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_DEST)};
        s.list->ResourceBarrier(2,b);s.list->CopyResource(s.shared.Get(),src);
        for(auto& v:b)std::swap(v.Transition.StateBefore,v.Transition.StateAfter);
        s.list->ResourceBarrier(2,b);check(s.list->Close(),"close copy");
        if(retainSource)s.source=src;
        ID3D12CommandList* list=s.list.Get();p.queue->ExecuteCommandLists(1,&list);
        check(p.queue->Signal(p.ready.Get(),serial),"signal source copy");
        p.last=s.serial=serial;InterlockedExchange64(&h->slots[i],serial);return true;
    }
    return false;
}

struct Consumer::Impl {
    struct Local {ComPtr<ID3D11Texture2D> image;uint64_t serial{};};
    Mapping mapping;
    ComPtr<ID3D11Device5> device;ComPtr<ID3D11DeviceContext4> context;
    ComPtr<ID3D11Fence> ready,done;
    std::array<ComPtr<ID3D11Texture2D>,count> shared;
    std::array<std::shared_ptr<Local>,count> local;
    uint64_t scheduled{},delivered{};
    Impl(const Endpoint& e,ID3D11Device* d){
        if(!d)throw std::invalid_argument("Missing overlay device");
        const auto n=prefix(e);mapping.open(n+L"control",false);
        auto* h=mapping.data;
        if(state(h)!=1||h->version!=1||h->pid!=e.producerPid||!h->width||!h->height||
           sdr(DXGI_FORMAT(h->format))==DXGI_FORMAT_UNKNOWN)throw std::runtime_error("Inactive or incompatible channel");
        check(d->QueryInterface(IID_PPV_ARGS(&device)),"D3D11 shared fences");
        ComPtr<ID3D11DeviceContext> ctx;d->GetImmediateContext(&ctx);check(ctx.As(&context),"D3D11 context4");
        ComPtr<IDXGIDevice> dx;check(d->QueryInterface(IID_PPV_ARGS(&dx)),"overlay DXGI device");
        ComPtr<IDXGIAdapter> ad;check(dx->GetAdapter(&ad),"overlay adapter");DXGI_ADAPTER_DESC desc{};
        check(ad->GetDesc(&desc),"adapter info");
        if(std::memcmp(&desc.AdapterLuid,&h->adapter,sizeof(LUID)))throw std::runtime_error("Overlay uses a different adapter");
        ComPtr<ID3D12Device> opener;check(D3D12CreateDevice(ad.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&opener)),"named NT handle resolver");
        const auto fence=[&](const std::wstring& name,ComPtr<ID3D11Fence>& result){
            Handle nt;check(opener->OpenSharedHandleByName(name.c_str(),GENERIC_ALL,&nt.p),"open fence name");
            check(device->OpenSharedFence(nt.p,IID_PPV_ARGS(&result)),"import shared fence");
        };
        fence(n+L"ready",ready);fence(n+L"done",done);
        for(unsigned i=0;i<count;++i){
            Handle nt;check(opener->OpenSharedHandleByName((n+std::to_wstring(i)).c_str(),GENERIC_ALL,&nt.p),"open color name");
            check(device->OpenSharedResource1(nt.p,IID_PPV_ARGS(&shared[i])),"import D3D12 color");
            D3D11_TEXTURE2D_DESC x{};shared[i]->GetDesc(&x);
            if(x.Width!=h->width||x.Height!=h->height||UINT(x.Format)!=h->format||x.ArraySize!=1||x.MipLevels!=1||x.SampleDesc.Count!=1)
                throw std::runtime_error("Shared descriptor mismatch");
            x.Usage=D3D11_USAGE_DEFAULT;x.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
            x.MiscFlags=D3D11_RESOURCE_MISC_SHARED;x.CPUAccessFlags=0;
            local[i]=std::make_shared<Local>();check(device->CreateTexture2D(&x,nullptr,&local[i]->image),"local overlay texture");
        }
        if(InterlockedCompareExchange(&h->claimed,1,0)!=0)throw std::runtime_error("Generation already has a consumer");
    }
};
Consumer::Consumer(Endpoint e,ID3D11Device* d):impl(std::make_unique<Impl>(e,d)){}
Consumer::~Consumer()=default;
bool Consumer::retired()const{return state(impl->mapping.data)!=1;}
Frame Consumer::poll(){
    auto& c=*impl;if(retired())return {};
    const auto completed=c.done->GetCompletedValue(),available=c.ready->GetCompletedValue();
    if(completed==UINT64_MAX||available==UINT64_MAX)throw std::runtime_error("overlay device removed");
    std::shared_ptr<Impl::Local> display;
    for(auto& l:c.local)if(l->serial>c.delivered&&l->serial<=completed&&(!display||display->serial<l->serial))display=l;
    if(display)c.delivered=display->serial;
    unsigned slot{};uint64_t newest=c.scheduled;
    for(unsigned i=0;i<count;++i){auto seq=read(&c.mapping.data->slots[i]);if(seq>newest && seq<=available){slot=i;newest=seq;}}
    if(newest>c.scheduled){
        for(auto& l:c.local){
            if(l.use_count()!=1||l->serial>completed)continue;
            check(c.context->Wait(c.ready.Get(),newest),"wait for source");
            c.context->CopyResource(l->image.Get(),c.shared[slot].Get());
            check(c.context->Signal(c.done.Get(),newest),"release shared slot");
            c.context->Flush();c.scheduled=l->serial=newest;break;
        }
    }
    if(display)return {display->image,display->serial,display};
    return {};
}
}
