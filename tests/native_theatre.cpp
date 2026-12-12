#include "transport.hpp"
#include <array>
#include <chrono>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace flvr::theatre;
namespace {
void ok(HRESULT hr,const char* what){if(FAILED(hr))throw std::runtime_error(std::format("{} {:08X}",what,static_cast<UINT>(hr)));}
void demand(bool test,const char* what){if(!test)throw std::runtime_error(what);}
struct H { HANDLE h{};~H(){if(h)CloseHandle(h);} };
ComPtr<IDXGIAdapter1> adapter(){
    ComPtr<IDXGIFactory6> f;ok(CreateDXGIFactory1(IID_PPV_ARGS(&f)),"factory");
    for(UINT i{};;i++){
        ComPtr<IDXGIAdapter1> a;
        if(f->EnumAdapterByGpuPreference(i,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,IID_PPV_ARGS(&a))==DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 d{};a->GetDesc1(&d);
        if(!(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)&&SUCCEEDED(D3D12CreateDevice(a.Get(),D3D_FEATURE_LEVEL_11_0,__uuidof(ID3D12Device),nullptr)))return a;
    }
    ComPtr<IDXGIAdapter1> a;ok(f->EnumWarpAdapter(IID_PPV_ARGS(&a)),"warp");return a;
}
struct Painter{
    ComPtr<ID3D12Device> d;ComPtr<ID3D12CommandQueue> q;ComPtr<ID3D12Resource> image;
    ComPtr<ID3D12DescriptorHeap> heap;ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> list;ComPtr<ID3D12Fence> timeline;H wake;uint64_t seq{};
    Painter(IDXGIAdapter* a,UINT w,UINT h,DXGI_FORMAT f){
        ok(D3D12CreateDevice(a,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&d)),"D3D12");
        D3D12_COMMAND_QUEUE_DESC qd{};ok(d->CreateCommandQueue(&qd,IID_PPV_ARGS(&q)),"queue");
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC x{};x.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;x.Width=w;x.Height=h;x.DepthOrArraySize=x.MipLevels=1;
        x.Format=f;x.SampleDesc.Count=1;x.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        ok(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&x,D3D12_RESOURCE_STATE_PRESENT,nullptr,IID_PPV_ARGS(&image)),"synthetic backbuffer");
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV,1,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
        ok(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap)),"RTV");d->CreateRenderTargetView(image.Get(),nullptr,heap->GetCPUDescriptorHandleForHeapStart());
        ok(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)),"paint allocator");
        ok(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&list)),"paint list");
        ok(list->Close(),"close paint");ok(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&timeline)),"paint fence");
        wake.h=CreateEvent(nullptr,FALSE,FALSE,nullptr);demand(wake.h,"paint event");
    }
    void draw(unsigned frame){
        if(seq && timeline->GetCompletedValue()<seq){
            ok(timeline->SetEventOnCompletion(seq,wake.h),"paint completion");
            demand(WaitForSingleObject(wake.h,3000)==WAIT_OBJECT_0,"paint timeout");
        }
        ok(alloc->Reset(),"reset paint");ok(list->Reset(alloc.Get(),nullptr),"record paint");
        D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={image.Get(),0,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_RENDER_TARGET};
        list->ResourceBarrier(1,&b);auto rtv=heap->GetCPUDescriptorHandleForHeapStart();
        float fill[]{frame/255.f,(255-frame)/255.f,85/255.f,1.f};
        float stamp[]{244/255.f,frame/255.f,116/255.f,1.f};D3D12_RECT rect{2,3,11,9};
        list->ClearRenderTargetView(rtv,fill,0,nullptr);list->ClearRenderTargetView(rtv,stamp,1,&rect);
        std::swap(b.Transition.StateBefore,b.Transition.StateAfter);list->ResourceBarrier(1,&b);
        ok(list->Close(),"paint close");ID3D12CommandList* a=list.Get();q->ExecuteCommandLists(1,&a);
        ok(q->Signal(timeline.Get(),++seq),"paint timeline");
    }
};
void verify(ID3D11Device* d,ID3D11DeviceContext* ctx,const Frame& frame){
    D3D11_TEXTURE2D_DESC x{};frame.texture->GetDesc(&x);x.Usage=D3D11_USAGE_STAGING;x.BindFlags=x.MiscFlags=0;x.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;ok(d->CreateTexture2D(&x,nullptr,&read),"test readback");
    ctx->CopyResource(read.Get(),frame.texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};ok(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped),"test map");
    const auto* bytes=static_cast<const BYTE*>(mapped.pData);auto n=static_cast<BYTE>(frame.serial);
    for(UINT y=0;y<x.Height;y++)for(UINT p=0;p<x.Width;p++){
        const bool mark=p>=2&&p<11&&y>=3&&y<9;
        std::array<BYTE,4> expect=mark?std::array<BYTE,4>{244,n,116,255}:std::array<BYTE,4>{n,static_cast<BYTE>(255-n),85,255};
        if(x.Format==DXGI_FORMAT_B8G8R8A8_UNORM)std::swap(expect[0],expect[2]);
        if(memcmp(bytes+y*mapped.RowPitch+p*4,expect.data(),4))throw std::runtime_error(std::format("Pixel mismatch at {},{} serial {}",p,y,frame.serial));
    }
    ctx->Unmap(read.Get(),0);
}
int receiver(Endpoint ep){
    const auto a=adapter();ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> ctx;
    ok(D3D11CreateDevice(a.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,nullptr,&ctx),"D3D11");
    Consumer c(ep,d.Get());
    H notice{OpenEventW(EVENT_MODIFY_STATE,FALSE,(L"Local\\QA-theatre-first-"+ep.generation).c_str())};
    demand(notice.h,"fixture handshake");
    bool rejected=false;try{Consumer duplicate(ep,d.Get());}catch(const std::exception&){rejected=true;}
    demand(rejected,"two consumers claimed the same slots");
    Frame held;unsigned verified=0;ULONGLONG stop=GetTickCount64()+12000;
    while(GetTickCount64()<stop){
        auto f=c.poll();
        if(!f.texture){Sleep(1);continue;}
        verify(d.Get(),ctx.Get(),f);++verified;
        if(!held.texture){demand(f.serial==3,"latest-only handoff");held=f;SetEvent(notice.h);}
        if(f.serial==45){
            verify(d.Get(),ctx.Get(),held);
            demand(verified>=3,"too few separate updates");
            std::cout<<"consumer verified "<<verified<<" whole images, retained serial "<<held.serial<<" unchanged\n";
            return 0;
        }
        Sleep(6);
    }
    throw std::runtime_error("Consumer timed out");
}
void test(DXGI_FORMAT format,UINT w,UINT h){
    auto a=adapter();DXGI_ADAPTER_DESC1 ad{};a->GetDesc1(&ad);
    std::wcout<<L"GPU: "<<ad.Description<<L", "<<w<<L"x"<<h<<L", format "<<format<<L"\n";
    Painter paint(a.Get(),w,h,format);auto ep=new_endpoint();Producer p(ep,paint.q.Get(),w,h,format);
    for(unsigned i=1;i<=3;i++){paint.draw(i);demand(p.offer(paint.image.Get(),i),"initial shared copy");}
    demand(!p.offer(paint.image.Get(),4),"producer failed to apply backpressure");
    demand(!p.offer(paint.image.Get(),3),"accepted repeated frame");
    H notice{CreateEventW(nullptr,TRUE,FALSE,(L"Local\\QA-theatre-first-"+ep.generation).c_str())};demand(notice.h,"fixture rendezvous");
    wchar_t exe[32768]{};demand(GetModuleFileNameW(nullptr,exe,32768)!=0,"fixture exe");
    auto command=std::format(L"\"{}\" --receive {} {}",exe,ep.producerPid,ep.generation);
    SECURITY_ATTRIBUTES inherit{sizeof(inherit),nullptr,TRUE};
    H log{CreateFileW((L"qa-theatre-fixture-"+ep.generation+L".tmp").c_str(),GENERIC_READ|GENERIC_WRITE,
        FILE_SHARE_READ|FILE_SHARE_DELETE,&inherit,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr)};
    H nul{CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&inherit,OPEN_EXISTING,0,nullptr)};
    demand(log.h!=INVALID_HANDLE_VALUE&&nul.h!=INVALID_HANDLE_VALUE,"fixture streams");
    STARTUPINFOW start{sizeof(start)};PROCESS_INFORMATION pi{};start.dwFlags=STARTF_USESTDHANDLES;
    start.hStdOutput=start.hStdError=log.h;start.hStdInput=nul.h;
    demand(CreateProcessW(exe,command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&pi),"start fixed fixture child");
    H process{pi.hProcess},thread{pi.hThread};
    auto readLog=[&]{SetFilePointer(log.h,0,nullptr,FILE_BEGIN);char text[4096]{};DWORD n{};
        if(ReadFile(log.h,text,sizeof(text)-1,&n,nullptr)&&n)std::cout.write(text,n)<<std::flush;};
    HANDLE childReady[]{notice.h,process.h};
    if(WaitForMultipleObjects(2,childReady,FALSE,6000)!=WAIT_OBJECT_0){readLog();throw std::runtime_error("initial shared color not received");}
    unsigned drops=0;
    for(unsigned i=4;i<=45;i++){
        paint.draw(i);auto end=GetTickCount64()+3000;
        while(!p.offer(paint.image.Get(),i)){++drops;demand(GetTickCount64()<end,"producer blocked");Sleep(1);}
        Sleep(1);
    }
    demand(WaitForSingleObject(process.h,8000)==WAIT_OBJECT_0,"fixture child still running");
    readLog();DWORD exit{};demand(GetExitCodeProcess(process.h,&exit)&&exit==0,"fixture child validation failed");
    p.retire();demand(!p.offer(paint.image.Get(),46),"retired generation submitted");
    std::cout<<"GPU source slots remained bounded through "<<drops<<" additional full-ring polls.\n";
}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc==4 && std::wstring_view(argv[1])==L"--receive")return receiver({DWORD(std::stoul(argv[2])),argv[3]});
        demand(argc==1,"invalid fixture arguments");test(DXGI_FORMAT_R8G8B8A8_UNORM,1920,1080);test(DXGI_FORMAT_B8G8R8A8_UNORM,113,67);
        std::cout<<"PASS real cross-process D3D12 to D3D11 transfer.\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
