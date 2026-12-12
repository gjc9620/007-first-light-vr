// SPDX-License-Identifier: GPL-3.0-or-later
#include "theatre_discovery.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
using namespace flvr::theatre;
namespace {
void require(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
void hr(HRESULT value,const char* reason){require(SUCCEEDED(value),reason);}
struct NativeWindow{
    HWND handle=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"FirstLightVR hidden resize test",WS_POPUP,
        0,0,80,60,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~NativeWindow(){if(handle)DestroyWindow(handle);}
};
void wait(ID3D12Device* d,ID3D12CommandQueue* q){
    ComPtr<ID3D12Fence> f;hr(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&f)),"fence");
    hr(q->Signal(f.Get(),1),"signal");
    hr(f->SetEventOnCompletion(1,nullptr),"wait");
}
}
int main()try{
    ComPtr<IDXGIFactory6> factory;hr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI factory");
    ComPtr<IDXGIAdapter1> adapter;hr(factory->EnumAdapterByGpuPreference(0,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,IID_PPV_ARGS(&adapter)),"adapter");
    ComPtr<ID3D12Device> device;hr(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)),"D3D12 device");
    ComPtr<ID3D12CommandQueue> q; D3D12_COMMAND_QUEUE_DESC qd{};hr(device->CreateCommandQueue(&qd,IID_PPV_ARGS(&q)),"GPU queue");
    NativeWindow window;require(window.handle!=nullptr,"hidden HWND");
    DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=80;desc.Height=60;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> base;hr(factory->CreateSwapChainForHwnd(q.Get(),window.handle,&desc,nullptr,nullptr,&base),"window swapchain");
    ComPtr<IDXGISwapChain3> swap;hr(base.As(&swap),"DXGI 1.4 swapchain");
    Discovery producer(GetCurrentProcessId()),companion(GetCurrentProcessId());
    const auto firstRequest=companion.request();require(producer.demand()==firstRequest,"first request");
    auto first=new_endpoint();Producer one(first,q.Get(),80,60,desc.Format);
    producer.publish(firstRequest,first,window.handle);require(companion.find(firstRequest)->generation==first.generation,"generation");
    require(companion.source_window(firstRequest)==window.handle,"exact published game HWND");
    require(!one.offer_present(swap.Get(),DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020,1),"PQ must be rejected");
    require(one.offer_present(swap.Get(),DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709,1),"primary offer");
    hr(swap->Present(0,0),"present");
    wait(device.Get(),q.Get());
    // Exercise the upstream reset order. A lingering backbuffer reference makes ResizeBuffers fail.
    hr(swap->ResizeBuffers(2,106,74,desc.Format,0),"resize while publisher and old inputs are alive");
    require(!one.offer_present(swap.Get(),DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709,2),"old dimensions");
    require(one.drained(),"copy finalized before resize");
    companion.shown(firstRequest,1,first.generation);require(producer.last_shown(firstRequest)==1,"runtime acknowledgement");
    companion.cancel(firstRequest);producer.withdraw();one.deactivate();
    require(!companion.find(firstRequest)&&producer.demand()==0,"stereo hides theatre");
    const auto next=companion.request();require(next!=firstRequest,"fresh subscription");
    companion.cancel(firstRequest);require(producer.demand()==next,"old consumer cannot cancel the new one");
    auto second=new_endpoint();Producer two(second,q.Get(),106,74,desc.Format);
    producer.publish(next,second);require(companion.find(next)->generation==second.generation,"resize generation");
    companion.shown(next,1,first.generation);require(producer.last_shown(next)==0,"retired textures cannot acknowledge a resized generation");
    require(!companion.find(firstRequest)&&producer.last_shown(next)==0,"old image rejected");
    require(two.offer_present(swap.Get(),DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709,2),"resized primary");
    hr(swap->Present(0,0),"resized present");two.retire();one.retire();
    Sleep(2100);require(producer.demand()==0,"disconnected consumer must expire");
    companion.heartbeat(firstRequest);require(producer.demand()==0,"obsolete consumer must remain expired");
    companion.heartbeat(next);require(producer.demand()==next,"current consumer heartbeat");
    std::cout<<"PASS hidden DXGI swapchain resized with GPU producer alive; fresh subscription, HDR rejection, ack and superseded requests.\n";
    return 0;
}catch(const std::exception& ex){std::cerr<<ex.what()<<"\n";return 1;}
