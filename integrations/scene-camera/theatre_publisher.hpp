// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "theatre_discovery.hpp"
#include "theatre_host.hpp"
#include "owned_output.hpp"
#include "reference_frame.hpp"
#include <format>

namespace flvr::theatre {
class GamePublisher {
    std::unique_ptr<Discovery> discovery;
    HMODULE sdkImage{};
    const void* validatedHost{};
    std::unique_ptr<Producer> writer, finishing;
    IUnknown* queueIdentity{};
    IDXGISwapChain3* swapIdentity{}; // Identity observations only; never own the SDK swapchain.
    HWND currentWindow{};
    UINT width{},height{};
    DXGI_FORMAT format{};
    uint64_t requestId{},retryAt{},nextColorCheck{},lastNotice{},lastVisible{};
    bool sdr{};
    std::string error;
    void disable(){
        if(!writer)return;
        discovery->withdraw();
        writer->deactivate();
        finishing=std::move(writer);
    }
    bool normalSdr(IDXGISwapChain3* swap,bool strict=false){
        DWORD enabled{},length=sizeof(enabled);
        const auto result=RegGetValueW(HKEY_CURRENT_USER,L"Software\\IO Interactive\\007 First Light",L"HDR",
            RRF_RT_REG_DWORD,nullptr,&enabled,&length);
        if(result!=ERROR_SUCCESS||enabled!=0)return false;
        ComPtr<IDXGIOutput> output; ComPtr<IDXGIOutput6> output6; DXGI_OUTPUT_DESC1 monitor{};
        if(SUCCEEDED(swap->GetContainingOutput(&output)) && output && SUCCEEDED(output.As(&output6))
           && SUCCEEDED(output6->GetDesc1(&monitor)))return monitor.ColorSpace==DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
        return !strict;
    }
public:
    // Discovery outlives registered game updates. Only read its shared page;
    // writer, swapchain and presentation state belong to the render thread.
    TheatreReceipt receipt() const {
        return discovery?discovery->receipt():TheatreReceipt{};
    }
    void start(){
        sdkImage=trusted_sdk_host(SDK());
        if(!sdkImage)throw std::runtime_error("Unrecognized active ZKntSDK release or shadow image");
        discovery=std::make_unique<Discovery>(GetCurrentProcessId());
    }
    ~GamePublisher(){if(discovery)discovery->withdraw();}
    // The theatre can be idle while gameplay is visible. Validate the primary
    // independently on each sparse request, without retaining its back buffer.
    bool reference(void* host,preview::ReferenceFrame& out,bool strict=true){
        if(!discovery||!host||image_for_vtable(host)!=sdkImage)return false;
        struct Surface {
            ID3D12CommandQueue* q{};IDXGISwapChain3* swap{};HWND window{};
            bool operator==(const Surface&) const=default;
        } first,again;
        auto snapshot=[&](Surface& s){
            return retail::snapshot(host,0x10,s.q)&&s.q&&retail::snapshot(host,0x18,s.swap)&&s.swap&&
                   retail::snapshot(host,0x20,s.window)&&s.window;
        };
        HWND actual{};DWORD pid{};DXGI_SWAP_CHAIN_DESC1 desc{},check{};
        if(!snapshot(first)||FAILED(first.swap->GetHwnd(&actual))||actual!=first.window||
           GetAncestor(actual,GA_ROOT)!=actual||!GetWindowThreadProcessId(actual,&pid)||pid!=GetCurrentProcessId()||
           first.q->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT||
           FAILED(first.swap->GetDesc1(&desc))||!desc.Width||!desc.Height||desc.SampleDesc.Count!=1||
           (desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM)||
           !normalSdr(first.swap,strict)||!snapshot(again)||first!=again||
           FAILED(first.swap->GetDesc1(&check))||check.Width!=desc.Width||check.Height!=desc.Height||
           check.Format!=desc.Format||check.SampleDesc.Count!=1)return false;
        out.width=desc.Width;out.height=desc.Height;out.queue=first.q;out.swap=first.swap;
        return true;
    }
    void present(void* host,uint64_t serial,void(*log)(std::string)){
        if(!discovery||!host)return;
        if(finishing && finishing->drained())finishing.reset();
        const auto wanted=discovery->demand();
        if(!wanted){if(writer)disable();return;}
        if(GetTickCount64()<retryAt)return;
        try {
            if(validatedHost!=host){
                if(image_for_vtable(host)!=sdkImage)throw std::runtime_error("Renderer does not belong to the verified SDK host image");
                validatedHost=host;
            }
            // DirectXTKRenderer's pinned e4af600 layout. RenderingHost::NotifyNewSwapChain
            // assigns this exact queue from the CreateSwapChain call that produced this HWND.
            ID3D12CommandQueue* q{}; IDXGISwapChain3* swap{}; HWND hostWindow{}, actual{}; DWORD pid{};
            if(!retail::snapshot(host,0x10,q)||!q||!retail::snapshot(host,0x18,swap)||!swap||
               !retail::snapshot(host,0x20,hostWindow)||!hostWindow||FAILED(swap->GetHwnd(&actual))||
               actual!=hostWindow||GetAncestor(actual,GA_ROOT)!=actual||!GetWindowThreadProcessId(actual,&pid)||pid!=GetCurrentProcessId()||
               q->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT)throw std::runtime_error("SDK primary window/queue identity unavailable");
            DXGI_SWAP_CHAIN_DESC1 desc{};
            if(FAILED(swap->GetDesc1(&desc))||!desc.Width||!desc.Height||desc.SampleDesc.Count!=1||
               (desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM))
                throw std::runtime_error("Primary output is outside the supported SDR formats");
            ComPtr<ID3D12Device> qd,sd;ComPtr<IUnknown> a,b;
            if(FAILED(q->GetDevice(IID_PPV_ARGS(&qd)))||FAILED(swap->GetDevice(IID_PPV_ARGS(&sd)))||
               FAILED(qd.As(&a))||FAILED(sd.As(&b))||a.Get()!=b.Get())throw std::runtime_error("SDK primary devices differ");
            const bool changed=q!=queueIdentity||swap!=swapIdentity||actual!=currentWindow||desc.Width!=width||
                desc.Height!=height||desc.Format!=format;
            const auto now=GetTickCount64();
            if(changed||now>=nextColorCheck){sdr=normalSdr(swap);nextColorCheck=now+1000;}
            if(!sdr)throw std::runtime_error("Game HDR or monitor color space is outside the SDR theatre path");
            if(changed || wanted!=requestId)disable();
            if(!writer){
                if(finishing)return;
                const auto ep=new_endpoint();
                writer=std::make_unique<Producer>(ep,q,desc.Width,desc.Height,desc.Format);
                width=desc.Width;height=desc.Height;format=desc.Format;queueIdentity=q;swapIdentity=swap;currentWindow=actual;
                requestId=wanted;lastNotice=lastVisible=0;discovery->publish(wanted,ep,actual);
                log(std::format("Native theatre primary HWND {:p}, SDK presentation queue {:p}, {}x{} format {}, request {}",
                    static_cast<void*>(actual),static_cast<void*>(q),width,height,unsigned(format),wanted));
            }
            if(writer->offer_present(swap,DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709,serial))error.clear();
            if(now>=lastNotice){
                const auto shown=discovery->last_shown(wanted);
                if(shown && shown!=lastVisible){log(std::format("Native theatre companion displayed primary Present {} on SteamVR overlay (current {}).",shown,serial));lastVisible=shown;}
                lastNotice=now+2000;
            }
        }catch(const std::exception& ex){
            if(writer)disable();
            if(error!=ex.what()){error=ex.what();log("Native theatre deferred: "+error);}
            retryAt=GetTickCount64()+1000;
        }
    }
};
}
