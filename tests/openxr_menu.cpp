// SPDX-License-Identifier: GPL-3.0-or-later
#include <initguid.h>
#include "menu.hpp"
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

using Microsoft::WRL::ComPtr;
using namespace flvr::oxr;
namespace flvr::oxr::detail {
HRESULT menu_native_interface(IUnknown*,REFIID,void**) noexcept;
}
namespace {
void check(bool ok,const char* label) { if (!ok) throw std::runtime_error(label); }
void hr(HRESULT result,const char* label) {
    if (FAILED(result)) throw std::runtime_error(std::string(label)+" HRESULT "+std::to_string(result));
}
struct Context {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> q;
    ComPtr<ID3D12Fence> fence;
    UINT64 count{};
    Context() {
        hr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI");
        ComPtr<IDXGIAdapter> warp;
        hr(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)),"WARP");
        hr(D3D12CreateDevice(warp.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)),"WARP device");
        q = queue(D3D12_COMMAND_LIST_TYPE_DIRECT);
        hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"fence");
    }
    ComPtr<ID3D12CommandQueue> queue(D3D12_COMMAND_LIST_TYPE type) {
        D3D12_COMMAND_QUEUE_DESC d{};d.Type=type;
        ComPtr<ID3D12CommandQueue> out;
        hr(device->CreateCommandQueue(&d,IID_PPV_ARGS(&out)),"queue");return out;
    }
    void drain() {
        hr(q->Signal(fence.Get(),++count),"signal"); hr(fence->SetEventOnCompletion(count,nullptr),"completion");
    }
    ComPtr<IDXGISwapChain3> swap(DXGI_FORMAT format,unsigned w,unsigned h) {
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width=w;d.Height=h;d.Format=format;d.SampleDesc.Count=1;
        d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;d.BufferCount=2;
        d.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;d.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
        ComPtr<IDXGISwapChain1> first;ComPtr<IDXGISwapChain3> out;
        hr(factory->CreateSwapChainForComposition(q.Get(),&d,nullptr,&first),"composition swapchain");
        hr(first.As(&out),"swapchain3");return out;
    }
    ComPtr<ID3D12Resource> buffer(D3D12_HEAP_TYPE type,UINT64 bytes,D3D12_RESOURCE_STATES state) {
        D3D12_HEAP_PROPERTIES hp{};hp.Type=type;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=bytes;
        d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> out;
        hr(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&out)),"staging buffer");return out;
    }
    static std::array<unsigned char,4> texel(unsigned x,unsigned y,unsigned seed) {
        return {static_cast<unsigned char>(x*3+y*7+seed),static_cast<unsigned char>(x*19+y*2-seed),
                static_cast<unsigned char>(x+5*y+19*seed),static_cast<unsigned char>(255-(x+y)%31)};
    }
    void pixels(ID3D12Resource* texture,bool upload,unsigned seed,ID3D12Fence* openAfterSubmit=nullptr) {
        const auto d=texture->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 bytes{};
        device->GetCopyableFootprints(&d,0,1,0,&fp,nullptr,nullptr,&bytes);
        auto staging=buffer(upload?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_READBACK,bytes,
                            upload?D3D12_RESOURCE_STATE_GENERIC_READ:D3D12_RESOURCE_STATE_COPY_DEST);
        auto cpu=[&](bool write) {
            unsigned char* mapped{};D3D12_RANGE read{0,write?0:static_cast<SIZE_T>(bytes)};
            hr(staging->Map(0,&read,reinterpret_cast<void**>(&mapped)),"map");
            bool matched=true;
            for(unsigned y=0;y<d.Height;++y)for(unsigned x=0;x<d.Width;++x){
                auto rgba=texel(x,y,seed);auto* p=mapped+fp.Offset+y*fp.Footprint.RowPitch+x*4;
                if(write) std::memcpy(p,rgba.data(),4); else if(std::memcmp(p,rgba.data(),4)!=0)matched=false;
            }
            D3D12_RANGE written{0,write?static_cast<SIZE_T>(bytes):0};staging->Unmap(0,&written);
            check(matched,"menu bytes changed");
        };
        if(upload)cpu(true);
        ComPtr<ID3D12CommandAllocator> a;ComPtr<ID3D12GraphicsCommandList> l;
        hr(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a)),"allocator");
        hr(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,a.Get(),nullptr,IID_PPV_ARGS(&l)),"commands");
        D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition={texture,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,D3D12_RESOURCE_STATE_COMMON,
                            upload?D3D12_RESOURCE_STATE_COPY_DEST:D3D12_RESOURCE_STATE_COPY_SOURCE};
        l->ResourceBarrier(1,&barrier);
        D3D12_TEXTURE_COPY_LOCATION tex{texture,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        D3D12_TEXTURE_COPY_LOCATION buf{staging.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        buf.PlacedFootprint=fp;
        if(upload)l->CopyTextureRegion(&tex,0,0,0,&buf,nullptr);else l->CopyTextureRegion(&buf,0,0,0,&tex,nullptr);
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
        l->ResourceBarrier(1,&barrier);hr(l->Close(),"close");ID3D12CommandList* raw=l.Get();
        q->ExecuteCommandLists(1,&raw);
        if(openAfterSubmit)hr(openAfterSubmit->Signal(1),"open gate after queueing consumer");
        drain();if(!upload)cpu(false);
    }
    void write(IDXGISwapChain3* s,unsigned seed) {
        ComPtr<ID3D12Resource> back;hr(s->GetBuffer(s->GetCurrentBackBufferIndex(),IID_PPV_ARGS(&back)),"back buffer");
        pixels(back.Get(),true,seed);
    }
};
// Never leave the simulated DIRECT queue waiting if a test assertion throws.
struct GpuGate {
    ComPtr<ID3D12Fence> fence;
    explicit GpuGate(Context& c) {
        hr(c.device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"gate");
        hr(c.q->Wait(fence.Get(),1),"queued gate");
    }
    ~GpuGate(){fence->Signal(1);}
};

void test_format(Context& c,DXGI_FORMAT format) {
    auto swap=c.swap(format,67,39);MenuQueue images;
    auto offer=[&](unsigned serial){return images.offer(c.q.Get(),swap.Get(),serial);};
    check(!offer(0)&&!images.take().image,"empty queue/serial zero");
    c.write(swap.Get(),21);
    {
        GpuGate gate(c);
        check(offer(1)&&!images.take().image,"unready copy returned");
    }
    c.drain();auto first=images.take();
    check(first.image&&first.serial==1&&first.lease&&!images.take().image,"first ready frame");
    check(!offer(1),"duplicate serial");c.pixels(first.image.Get(),false,21);
    check(first.image->GetDesc().Format==format,"format changed");
    auto secondQueue=c.queue(D3D12_COMMAND_LIST_TYPE_DIRECT);
    auto wrongType=c.queue(D3D12_COMMAND_LIST_TYPE_COPY);
    check(!images.offer(secondQueue.Get(),swap.Get(),2)&&!images.offer(wrongType.Get(),swap.Get(),2),"source queue changed");
    c.write(swap.Get(),34);check(offer(2),"second offer");c.drain();auto second=images.take();
    c.write(swap.Get(),48);check(offer(3),"third offer");c.drain();auto third=images.take();
    check(second.image&&third.image&&first.image.Get()!=second.image.Get()&&second.image.Get()!=third.image.Get(),"leased slot alias");
    c.pixels(first.image.Get(),false,21);c.pixels(second.image.Get(),false,34);c.pixels(third.image.Get(),false,48);
    auto copyOfLease=first;first={};
    check(!offer(4),"reused outstanding copied lease");
    {
        GpuGate gate(c);
        copyOfLease={};check(!offer(4),"reused slot before consumer queue fence");
    }
    c.drain();check(offer(4),"released slot not reused");c.drain();
    check(!offer(5),"overwrote last GPU-ready menu under pressure");
    second={};third={};c.drain();check(offer(5)&&offer(6),"pressure offers");c.drain();
    auto latest=images.take();check(latest.serial==6&&!images.take().image,"stale frame after latest take");
    c.pixels(latest.image.Get(),false,48);
    hr(swap->ResizeBuffers(2,91,43,format,0),"ResizeBuffers with an outstanding lease");
    c.write(swap.Get(),60);check(offer(7),"offer resized");c.drain();auto resized=images.take();
    check(resized.serial==7&&resized.image->GetDesc().Width==91&&resized.image->GetDesc().Height==43,"resized dimensions");
    c.pixels(resized.image.Get(),false,60);c.pixels(latest.image.Get(),false,48);
    images.reset();check(!images.take().image,"stale published frame after reset");
    check(offer(1),"new generation serial rejected");c.drain();auto newGeneration=images.take();
    check(newGeneration.serial==1&&resized.image.Get()!=newGeneration.image.Get(),"reset reused leased image");
}

void test_ordered_lease(Context& c,DXGI_FORMAT format) {
    auto swap=c.swap(format,67,39);
    auto other=c.queue(D3D12_COMMAND_LIST_TYPE_DIRECT);
    MenuQueue images;
    auto offer=[&](std::uint64_t serial){return images.offer(c.q.Get(),swap.Get(),serial);};
    c.write(swap.Get(),11);
    check(offer(20),"offer older original");
    c.write(swap.Get(),73); // Leaves serial 20 ready and changes the source for 21.
    {
        GpuGate gate(c);
        check(offer(21),"offer blocked original");
        check(!images.take_on(nullptr,0).image&&!images.take_on(other.Get(),0).image&&
              !images.take_on(other.Get(),99).image,
              "foreign or null consumer queue accepted");
        auto latest=images.take_on(c.q.Get(),20);
        check(latest.image&&latest.lease&&latest.serial==21,"ordered consumer preferred the completed older image");
        check(!images.take().image&&!images.take_on(c.q.Get(),0).image,"older original survived newest take");
        check(offer(22),"second ordered offer");
        auto second=images.take_on(c.q.Get(),22);
        check(offer(23),"third ordered offer");
        auto third=images.take_on(c.q.Get(),23);
        check(second.serial==22&&third.serial==23&&second.lease&&third.lease&&
              latest.image.Get()!=second.image.Get()&&latest.image.Get()!=third.image.Get()&&
              second.image.Get()!=third.image.Get(),"overlapping ordered leases");
        check(!offer(24),"overwrote a pending ordered lease");
        // Enqueue the actual read on the exact DIRECT queue before letting the producer progress.
        c.pixels(latest.image.Get(),false,73,gate.fence.Get());
        check(!offer(24),"producer completion invalidated a live consumer lease");
    }
    c.drain();
    {
        GpuGate gate(c);
        check(offer(24)&&!images.take_on(c.q.Get(),25).image,"ordered take accepted a pre-boundary serial");
    }
    c.drain();
    check(!images.take_on(c.q.Get(),0).image&&!images.take().image,"discarded pre-boundary image resurfaced");
    {
        GpuGate gate(c);
        check(offer(25),"offer before reset");
        images.reset();
        check(!images.take_on(c.q.Get(),0).image,"reset returned a pending image");
    }
    c.drain();
    check(!images.take().image,"reset image resurfaced on completion");
    c.write(swap.Get(),97);
    check(offer(1),"new generation did not accept serial 1");
    auto fresh=images.take_on(c.q.Get(),0);
    check(fresh.serial==1&&fresh.image&&fresh.lease,"unbounded ordered take after reset");
    c.pixels(fresh.image.Get(),false,97);
}

// Emulate the Streamline retrieve-base COM contract without a vendor runtime.
// The backing object is real WARP. Unexpected fallbacks are counted explicitly.
class Published final : public IUnknown {
public:
    explicit Published(IUnknown* base):backing(base){}
    HRESULT baseResult=S_OK;
    bool nullBase{};
    unsigned fallbacks{};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        static constexpr GUID retrieve{0xadec44e2,0x61f0,0x45c3,{0xad,0x9f,0x1b,0x37,0x37,0x92,0x84,0xff}};
        if(!out)return E_POINTER;
        *out=nullptr;
        if(iid==retrieve){
            if(FAILED(baseResult)||nullBase)return baseResult;
            return backing->QueryInterface(IID_IUnknown,out);
        }
        if(iid==IID_IUnknown){*out=static_cast<IUnknown*>(this);AddRef();return S_OK;}
        ++fallbacks;
        return backing->QueryInterface(iid,out);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
private:
    ComPtr<IUnknown> backing;
    ULONG refs=1;
};
void test_published_interfaces(Context& c) {
    const auto buf=c.buffer(D3D12_HEAP_TYPE_READBACK,256,D3D12_RESOURCE_STATE_COPY_DEST);
    const auto tryType=[]<class T>(T* underlying){
        Published proxy(underlying);
        ComPtr<T> result;
        hr(detail::menu_native_interface(&proxy,IID_PPV_ARGS(&result)),"Unwrap published object");
        ComPtr<IUnknown> expected,got;
        hr(underlying->QueryInterface(IID_PPV_ARGS(&expected)),"Underlying identity");
        hr(result.As(&got),"Returned identity");
        check(expected.Get()==got.Get()&&!proxy.fallbacks,"Unwrap did not return the native identity");
        proxy.baseResult=E_NOINTERFACE;
        hr(detail::menu_native_interface(&proxy,IID_PPV_ARGS(&result)),"Ordinary COM object");
        check(result&&proxy.fallbacks==1,"Plain COM path did not request the actual interface");
        proxy.baseResult=E_ACCESSDENIED;
        check(detail::menu_native_interface(&proxy,IID_PPV_ARGS(&result))==E_ACCESSDENIED&&!result&&proxy.fallbacks==1,
              "A failed proxy lookup was treated as a native object");
        proxy.baseResult=S_OK;proxy.nullBase=true;
        check(FAILED(detail::menu_native_interface(&proxy,IID_PPV_ARGS(&result)))&&!result&&proxy.fallbacks==1,
              "An empty proxy base was accepted");
    };
    tryType(c.q.Get());tryType(c.device.Get());tryType(buf.Get());
    std::cout<<"PASS Streamline retrieve-base and ordinary COM for WARP queue/device/resource, strict failures\n";
}

void test_wrong_device(Context& c) {
#ifdef __ID3D12DeviceFactory_INTERFACE_DEFINED__
    ComPtr<ID3D12DeviceFactory> factory;
    if (FAILED(D3D12GetInterface(CLSID_D3D12DeviceFactory,IID_PPV_ARGS(&factory)))) {
        std::cout<<"SKIP isolated WARP device factory unavailable\n";return;
    }
    hr(factory->SetFlags(D3D12_DEVICE_FACTORY_FLAG_DISALLOW_STORING_NEW_DEVICE_AS_SINGLETON),"device isolation");
    ComPtr<IDXGIAdapter> warp;hr(c.factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)),"second WARP");
    ComPtr<ID3D12Device> other;
    hr(factory->CreateDevice(warp.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&other)),"isolated WARP device");
    ComPtr<IUnknown> one,two;hr(c.device.As(&one),"device identity 1");hr(other.As(&two),"device identity 2");
    check(one.Get()!=two.Get(),"test did not isolate WARP device instances");
    D3D12_COMMAND_QUEUE_DESC qd{};ComPtr<ID3D12CommandQueue> foreign;
    hr(other->CreateCommandQueue(&qd,IID_PPV_ARGS(&foreign)),"foreign WARP queue");
    auto swap=c.swap(DXGI_FORMAT_R8G8B8A8_UNORM,31,29);MenuQueue menu;
    check(!menu.offer(foreign.Get(),swap.Get(),1)&&!menu.take().image,"accepted foreign device");
    check(menu.offer(c.q.Get(),swap.Get(),1),"rejection bound queue to wrong device");c.drain();
    std::cout<<"PASS rejected an independent WARP D3D12 device on the same adapter\n";
#endif
}
}
int main() try {
    Context context;
    test_published_interfaces(context);
    test_wrong_device(context);
    test_format(context,DXGI_FORMAT_R8G8B8A8_UNORM);
    test_format(context,DXGI_FORMAT_B8G8R8A8_UNORM);
    test_ordered_lease(context,DXGI_FORMAT_R8G8B8A8_UNORM);
    test_ordered_lease(context,DXGI_FORMAT_B8G8R8A8_UNORM);
    auto hdr=context.swap(DXGI_FORMAT_R10G10B10A2_UNORM,31,29);
    MenuQueue reject;check(!reject.offer(context.q.Get(),hdr.Get(),1),"10-bit HDR format");
    MenuImage survivor;
    {
        auto swap=context.swap(DXGI_FORMAT_R8G8B8A8_UNORM,31,29);MenuQueue menu;
        context.write(swap.Get(),100);check(menu.offer(context.q.Get(),swap.Get(),1),"survivor offer");
        context.drain();survivor=menu.take();
    }
    check(survivor.image&&survivor.lease,"image did not outlive queue");
    context.pixels(survivor.image.Get(),false,100);survivor={};
    hr(context.device->GetDeviceRemovedReason(),"device health");
    std::cout<<"PASS WARP composition RGBA/BGRA byte identity, fenced input/leases, resize, reset, latest serial, queue lifetime and format rejection\n";
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
