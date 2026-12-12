// Window capture and SteamVR theatre for 007 First Light.
#include <windows.h>
#include <Xinput.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwmapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <openvr.h>
#include "presentation_signal.hpp"
#include "compact_desktop.hpp"
#include "recenter.hpp"
#include "theatre_discovery.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

using namespace winrt;
namespace cap = winrt::Windows::Graphics::Capture;
namespace dx = winrt::Windows::Graphics::DirectX;
using dx::Direct3D11::IDirect3DDevice;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using winrt::Windows::Foundation::Metadata::ApiInformation;

static std::atomic_bool stopping{};
static BOOL WINAPI interrupt(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
    stopping = true;
    return TRUE;
}

static bool owned_window(HWND hwnd,DWORD pid){
    DWORD actual{};
    return hwnd && GetWindowThreadProcessId(hwnd,&actual) && actual==pid && GetAncestor(hwnd,GA_ROOT)==hwnd;
}
struct Candidate { HWND hwnd{}; bool ambiguous{}; DWORD requiredPid{}; };
static BOOL CALLBACK consider_window(HWND hwnd, LPARAM param) {
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) || (GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)) return TRUE;
    DWORD cloaked{};
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) return TRUE;
    DWORD pid{};
    GetWindowThreadProcessId(hwnd, &pid);
    auto& choice = *reinterpret_cast<Candidate*>(param);
    if (choice.requiredPid && choice.requiredPid != pid) return TRUE;
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) return TRUE;
    wchar_t path[32768];
    DWORD length = ARRAYSIZE(path);
    const bool ok = QueryFullProcessImageNameW(proc, 0, path, &length) != FALSE;
    CloseHandle(proc);
    if (!ok) return TRUE;
    const wchar_t* name = wcsrchr(path, L'\\');
    if (_wcsicmp(name ? name + 1 : path, L"007FirstLight.exe") != 0) return TRUE;
    RECT rect{};
    GetClientRect(hwnd, &rect);
    const int64_t area = int64_t(rect.right) * rect.bottom;
    if(area<=0)return TRUE;
    if(choice.hwnd){choice.ambiguous=true;return FALSE;}
    choice.hwnd=hwnd;
    return TRUE;
}

static HWND game_window(DWORD expectedPid=0) {
    Candidate found{nullptr,false,expectedPid};
    EnumWindows(consider_window, reinterpret_cast<LPARAM>(&found));
    return found.ambiguous?nullptr:found.hwnd;
}

struct Graphics {
    com_ptr<ID3D11Device> device;
    com_ptr<ID3D11DeviceContext> context;
    IDirect3DDevice interop{nullptr};
    explicit Graphics(int adapter) {
        com_ptr<IDXGIAdapter1> gpu;
        if (adapter >= 0) {
            com_ptr<IDXGIFactory1> factory;
            check_hresult(CreateDXGIFactory1(IID_PPV_ARGS(factory.put())));
            check_hresult(factory->EnumAdapters1(adapter, gpu.put()));
        }
        check_hresult(D3D11CreateDevice(gpu.get(), gpu ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
            nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, device.put(), nullptr, context.put()));
        auto dxgi = device.as<IDXGIDevice>();
        com_ptr<IInspectable> inspectable;
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.get(), inspectable.put()));
        interop = inspectable.as<IDirect3DDevice>();
    }
};

class Capture {
    Graphics& gpu;
    cap::GraphicsCaptureItem item{nullptr};
    cap::Direct3D11CaptureFramePool pool{nullptr};
    cap::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 size{};
    com_ptr<ID3D11Texture2D> texture;
    static constexpr auto format = dx::DirectXPixelFormat::B8G8R8A8UIntNormalized;
public:
    Capture(HWND hwnd, Graphics& gpu) : gpu(gpu) {
        auto factory = get_activation_factory<cap::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        check_hresult(factory->CreateForWindow(hwnd, guid_of<cap::GraphicsCaptureItem>(), put_abi(item)));
        size = item.Size();
        pool = cap::Direct3D11CaptureFramePool::CreateFreeThreaded(gpu.interop, format, 2, size);
        session = pool.CreateCaptureSession(item);
        if (ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession", L"MinUpdateInterval"))
            session.MinUpdateInterval(winrt::Windows::Foundation::TimeSpan{0});
        session.StartCapture();
    }
    ~Capture() {
        try { session.Close(); pool.Close(); } catch (...) {}
    }
    ID3D11Texture2D* next() {
        auto frame = pool.TryGetNextFrame();
        if (!frame) return nullptr;
        auto newer = pool.TryGetNextFrame();
        if (newer) frame = std::move(newer);
        const auto content = frame.ContentSize();
        if (content.Width < 1 || content.Height < 1) return nullptr;
        if (content.Width != size.Width || content.Height != size.Height) {
            frame = nullptr;
            pool.Recreate(gpu.interop, format, 2, content);
            size = content;
            texture = nullptr;
            return nullptr;
        }
        auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        com_ptr<ID3D11Texture2D> source;
        check_hresult(access->GetInterface(IID_PPV_ARGS(source.put())));
        D3D11_TEXTURE2D_DESC desc{};
        source->GetDesc(&desc);
        if (desc.Width < UINT(size.Width) || desc.Height < UINT(size.Height)) return nullptr;
        if (!texture) {
            desc.Width = size.Width;
            desc.Height = size.Height;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            desc.CPUAccessFlags = 0;
            desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
            desc.Usage = D3D11_USAGE_DEFAULT;
            check_hresult(gpu.device->CreateTexture2D(&desc, nullptr, texture.put()));
        }
        D3D11_BOX box{0, 0, 0, UINT(size.Width), UINT(size.Height), 1};
        gpu.context->CopySubresourceRegion(texture.get(), 0, 0, 0, 0, source.get(), 0, &box);
        gpu.context->Flush();
        return texture.get();
    }
};

static void overlay_check(vr::EVROverlayError err) {
    if (err != vr::VROverlayError_None) throw std::runtime_error(vr::VROverlay()->GetOverlayErrorNameFromEnum(err));
}

struct Runtime {
    vr::IVRSystem* system{};
    Runtime() {
        vr::EVRInitError err{};
        system = vr::VR_Init(&err, vr::VRApplication_Overlay);
        if (err != vr::VRInitError_None) throw std::runtime_error(vr::VR_GetVRInitErrorAsEnglishDescription(err));
    }
    ~Runtime() { vr::VR_Shutdown(); }
};

class Screen {
    vr::IVROverlay* api = vr::VROverlay();
    vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
    bool placed{};
public:
    Screen() {
        if (!api) throw std::runtime_error("SteamVR overlay interface unavailable");
        overlay_check(api->CreateOverlay("firstlightvr.theatre", "First Light VR", &handle));
    }
    ~Screen() { api->DestroyOverlay(handle); }
    bool center(vr::IVRSystem* system) {
        vr::TrackedDevicePose_t pose{};
        system->GetDeviceToAbsoluteTrackingPose(vr::TrackingUniverseStanding, 0, &pose, 1);
        if (!pose.bPoseIsValid || !pose.bDeviceIsConnected) return false;
        const auto& h = pose.mDeviceToAbsoluteTracking;
        const auto placement=flvr::upright_screen(h.m[0][2],h.m[2][2],h.m[0][3],h.m[1][3],h.m[2][3]);
        if(!placement)return false;
        const auto [x,z,tx,ty,tz]=*placement;
        vr::HmdMatrix34_t screen{{{z,0,x,tx},{0,1,0,ty},{-x,0,z,tz}}};
        overlay_check(api->SetOverlayTransformAbsolute(handle, vr::TrackingUniverseStanding, &screen));
        overlay_check(api->SetOverlayWidthInMeters(handle, 3.2f));
        placed = true;
        return true;
    }
    bool ready() const { return placed; }
    bool dashboardVisible() const { return api->IsDashboardVisible(); }
    void present(ID3D11Texture2D* texture) {
        vr::Texture_t image{ texture, vr::TextureType_DirectX, vr::ColorSpace_Gamma };
        overlay_check(api->SetOverlayTexture(handle, &image));
        if (!api->IsOverlayVisible(handle)) overlay_check(api->ShowOverlay(handle));
    }
    void hide() { overlay_check(api->HideOverlay(handle)); overlay_check(api->ClearOverlayTexture(handle)); }
};

// Exercise the GPU capture path against a known red window without a game or headset.
static int self_test() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"FirstLightVRCaptureTest";
    wc.hbrBackground = CreateSolidBrush(RGB(220, 32, 16));
    check_bool(RegisterClassW(&wc));
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Capture self-test", WS_POPUP | WS_VISIBLE,
        32, 32, 256, 128, nullptr, nullptr, wc.hInstance, nullptr);
    check_pointer(hwnd);
    UpdateWindow(hwnd);
    Graphics gpu(-1);
    Capture capture(hwnd, gpu);
    for (auto end = Clock::now() + 8s; Clock::now() < end; Sleep(10)) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        auto* image = capture.next();
        if (!image) continue;
        D3D11_TEXTURE2D_DESC desc{};
        image->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = desc.MiscFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        com_ptr<ID3D11Texture2D> readback;
        check_hresult(gpu.device->CreateTexture2D(&desc, nullptr, readback.put()));
        gpu.context->CopyResource(readback.get(), image);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(gpu.context->Map(readback.get(), 0, D3D11_MAP_READ, 0, &mapped));
        auto* pixel = static_cast<uint8_t*>(mapped.pData) + (desc.Height / 2) * mapped.RowPitch + (desc.Width / 2) * 4;
        const bool red = pixel[2] > 160 && pixel[1] < 90 && pixel[0] < 90;
        gpu.context->Unmap(readback.get(), 0);
        if (red) {
            std::cout << "PASS: captured a known red test window through the GPU (" << desc.Width << "x" << desc.Height << ").\n";
            return 0;
        }
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    throw std::runtime_error("Test failed: no matching window pixels received within eight seconds");
}

static int test_game_capture() {
    HWND hwnd = game_window();
    if (!hwnd) throw std::runtime_error("Start the game before testing window capture");
    Graphics gpu(-1);
    Capture capture(hwnd, gpu);
    for (auto end = Clock::now() + 10s; Clock::now() < end; Sleep(5)) {
        auto* frame = capture.next();
        if (!frame) continue;
        D3D11_TEXTURE2D_DESC desc{};
        frame->GetDesc(&desc);
        desc.BindFlags = desc.MiscFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        com_ptr<ID3D11Texture2D> copy;
        check_hresult(gpu.device->CreateTexture2D(&desc, nullptr, copy.put()));
        gpu.context->CopyResource(copy.get(), frame);
        D3D11_MAPPED_SUBRESOURCE data{};
        check_hresult(gpu.context->Map(copy.get(), 0, D3D11_MAP_READ, 0, &data));
        int minLuma = 255, maxLuma = 0;
        for (UINT y = desc.Height / 32; y < desc.Height; y += std::max(1u, desc.Height / 16)) {
            auto* row = static_cast<uint8_t*>(data.pData) + y * data.RowPitch;
            for (UINT x = desc.Width / 32; x < desc.Width; x += std::max(1u, desc.Width / 16)) {
                const auto* p = row + 4 * x;
                const int luma = (p[0] + 2 * p[1] + p[2]) / 4;
                minLuma = std::min(minLuma, luma);
                maxLuma = std::max(maxLuma, luma);
            }
        }
        gpu.context->Unmap(copy.get(), 0);
        if (maxLuma - minLuma >= 16) {
            std::cout << "PASS: nonuniform game window image, " << desc.Width << "x" << desc.Height
                      << ", sampled luma range " << minLuma << ".." << maxLuma << ".\n";
            return 0;
        }
    }
    throw std::runtime_error("No nonuniform game image captured within ten seconds");
}

int wmain(int argc, wchar_t** argv) try {
    init_apartment(apartment_type::multi_threaded);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (argc == 2 && std::wstring_view(argv[1]) == L"--probe") {
        std::cout << "Window capture supported: " << cap::GraphicsCaptureSession::IsSupported()
                  << "\nSteamVR runtime installed: " << vr::VR_IsRuntimeInstalled()
                  << "\nHeadset reported present: " << vr::VR_IsHmdPresent()
                  << "\nVisible game window: " << (game_window() != nullptr) << "\n";
        return 0;
    }
    if (argc == 2 && std::wstring_view(argv[1]) == L"--self-test") return self_test();
    if (argc == 2 && std::wstring_view(argv[1]) == L"--test-game-capture") return test_game_capture();
    const bool verify = argc == 2 && std::wstring_view(argv[1]) == L"--test-theatre";
    DWORD requiredPid{};
    winrt::handle owner;
    const bool compact = argc==4 && std::wstring_view(argv[3])==L"--compact-desktop";
    if((argc==3 || compact) && std::wstring_view(argv[1])==L"--game-pid") {
        wchar_t* end{};
        errno=0;
        const unsigned long parsed=wcstoul(argv[2],&end,10);
        if(errno || !parsed || !end || *end || argv[2][0]==L'-') return 2;
        requiredPid=static_cast<DWORD>(parsed);
        owner.attach(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,requiredPid));
        wchar_t executable[32768]{};DWORD length=ARRAYSIZE(executable);
        if(!owner||!QueryFullProcessImageNameW(owner.get(),0,executable,&length))return 2;
        const auto* base=wcsrchr(executable,L'\\');
        if(!base||_wcsicmp(base+1,L"007FirstLight.exe"))return 2;
    }
    if (argc != 1 && !verify && !requiredPid) {
        std::cout << "FirstLightVR.exe [--game-pid PID [--compact-desktop] | --probe | --self-test | --test-game-capture | --test-theatre]\n";
        return 2;
    }
    const bool wgcSupported=cap::GraphicsCaptureSession::IsSupported();
    SetConsoleCtrlHandler(interrupt, TRUE);
    std::cout << "Waiting for the 007 First Light window. Ctrl+C exits.\n" << std::flush;
    HWND hwnd{};
    while (!stopping && !requiredPid && !(hwnd = game_window())) {
        if(owner && WaitForSingleObject(owner.get(),0)!=WAIT_TIMEOUT)return 0;
        if (verify) throw std::runtime_error("Start the game before testing the theatre");
        Sleep(250);
    }
    if (stopping) return 0;
    DWORD gamePid=requiredPid;
    if(!gamePid){
        GetWindowThreadProcessId(hwnd,&gamePid);
        owner.attach(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,gamePid));
        if(!owner)return verify?1:0;
    }
    else hwnd=game_window(gamePid);
    const auto alive=[&]{return owner?WaitForSingleObject(owner.get(),0)==WAIT_TIMEOUT:IsWindow(hwnd)!=FALSE;};
    winrt::handle sessionLock;
    if(!verify) {
        const auto name=L"Local\\FirstLightVR.Theatre."+std::to_wstring(gamePid);
        sessionLock.attach(CreateMutexW(nullptr,FALSE,name.c_str()));
        if(!sessionLock)throw winrt::hresult_error(HRESULT_FROM_WIN32(GetLastError()));
        if(GetLastError()==ERROR_ALREADY_EXISTS)return 0;
    }
    std::optional<Runtime> runtime;
    std::string previousError;
    while(!stopping && alive() && !runtime) {
        try { runtime.emplace(); }
        catch(const std::runtime_error& error) {
            if(verify) throw;
            if(previousError!=error.what()) {previousError=error.what();std::cout<<"Waiting for SteamVR: "<<previousError<<"\n"<<std::flush;}
            if(owner) {if(WaitForSingleObject(owner.get(),1500)!=WAIT_TIMEOUT)return 0;}
            else Sleep(1500);
        }
    }
    if(!runtime)return 0;
    int gpuIndex = -1;
    runtime->system->GetDXGIOutputInfo(&gpuIndex);
    if (gpuIndex < 0) throw std::runtime_error("SteamVR did not identify the headset GPU");
    Graphics gpu(gpuIndex);
    Screen screen;
    flvr::StereoSignal stereo(gamePid);
    std::optional<flvr::CompactDesktop> desktop;
    if(compact)desktop.emplace(gamePid,owner.get(),LR"(Software\IO Interactive\007 First Light)");
    HWND primaryWindow{};
    std::optional<Capture> capture;
    std::cout << "Waiting for headset tracking and a game frame. F8 or double-click L3 to recentre the screen. Ctrl+C exits.\n" << std::flush;
    std::unique_ptr<flvr::theatre::Discovery> discovery;
    try{discovery=std::make_unique<flvr::theatre::Discovery>(gamePid);}
    catch(const std::exception& e){std::cout<<"Native theatre discovery: "<<e.what()<<"\n";}
    uint64_t request{};
    std::unique_ptr<flvr::theatre::Consumer> consumer;
    flvr::theatre::Frame displayed;
    std::wstring generation;
    auto lastNative=Clock::time_point::min();
    auto nextHeartbeat=Clock::time_point::min();
    auto retryWgc=Clock::time_point::min(),lookupWindow=Clock::time_point::min(),retryNative=Clock::time_point::min();
    struct CancelRequest {
        Screen& screen;flvr::theatre::Discovery* discovery;uint64_t& request;
        ~CancelRequest(){
            try{screen.hide();}catch(...){}
            if(discovery && request){discovery->shown(request,0);discovery->cancel(request);}
        }
    } cancelOnExit{screen,discovery.get(),request};
    flvr::ForegroundHotkey recenter;
    flvr::RecenterButtons controllers;
    flvr::PendingCenter pendingCenter;
    static_assert(XUSER_MAX_COUNT==4);
    bool haveImage = false;
    const auto deadline = Clock::now() + 20s;
    while (!stopping && alive()) {
        if (verify && Clock::now() > deadline) throw std::runtime_error("Theatre verification timed out");
        vr::VREvent_t event{};
        bool dashboardChanged=false;
        while (runtime->system->PollNextEvent(&event, sizeof(event))) {
            if(event.eventType==vr::VREvent_DashboardActivated||event.eventType==vr::VREvent_DashboardDeactivated)
                dashboardChanged=true;
            if (event.eventType == vr::VREvent_Quit) {
                runtime->system->AcknowledgeQuit_Exiting();
                return verify ? 1 : 0;
            }
        }
        const auto now=Clock::now();
        if(now>=lookupWindow) {
            auto current=discovery&&request?discovery->source_window(request):nullptr;
            if(!current)current=game_window(gamePid);
            if(current!=hwnd){
                capture.reset();hwnd=current;
                if(haveImage&&!displayed.texture){screen.hide();haveImage=false;}
            }
            lookupWindow=now+1s;
        }
        const bool inStereo=stereo.active();
        // Remember the verified swapchain window while the theatre is hidden.
        // Some game-owned helper windows can also come to the foreground.
        if(discovery && request) {
            if(auto source=discovery->source_window(request))primaryWindow=source;
        }
        if(!owned_window(primaryWindow,gamePid))primaryWindow=nullptr;
        if(desktop)desktop->update(primaryWindow,inStereo,GetTickCount64());
        const auto target=primaryWindow?primaryWindow:hwnd;
        const bool gameActive=target && owned_window(target,gamePid) && !IsIconic(target) &&
                              flvr::active_input_thread(target);
        const bool focused=flvr::recenter_focus(gameActive,dashboardChanged,[&]{return screen.dashboardVisible();});
        const auto ticks=static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count());
        const bool keyboard=recenter.poll(focused,[]{return (GetAsyncKeyState(VK_F8)&0x8000)!=0;});
        const bool controller=controllers.poll(focused,ticks,[](unsigned i)->std::optional<bool>{
            XINPUT_STATE state{};
            if(XInputGetState(i,&state)!=ERROR_SUCCESS)return {};
            return (state.Gamepad.wButtons&XINPUT_GAMEPAD_LEFT_THUMB)!=0;
        });
        pendingCenter.update(screen.ready(),focused,keyboard||controller,ticks,[&]{
            if(screen.ready() && (!owned_window(target,gamePid)||!flvr::active_input_thread(target)||
                                  screen.dashboardVisible()))return false;
            return screen.center(runtime->system);
        });
        if ((owned_window(hwnd,gamePid) && IsIconic(hwnd)) || inStereo) {
            if(haveImage)screen.hide();
            if(discovery&&request){discovery->shown(request,0);discovery->cancel(request);request=0;}
            haveImage=false;displayed={};consumer.reset();generation.clear();capture.reset();
            lastNative=Clock::time_point::min();
            Sleep(controllers.connected()?8:30);continue;
        }
        if(screen.ready()){
            if(discovery && !request)request=discovery->request();
            if(discovery && request && now>=nextHeartbeat){discovery->heartbeat(request);nextHeartbeat=now+250ms;}
            flvr::theatre::Frame native;
            if(discovery && now>=retryNative){
                try{
                    auto ep=discovery->find(request);
                    if(consumer && (consumer->retired()||!ep||generation!=ep->generation)){
                        if(displayed.texture && haveImage){screen.hide();haveImage=false;}
                        displayed={};consumer.reset();generation.clear();lastNative=Clock::time_point::min();
                    }
                    if(ep && !consumer){
                        consumer=std::make_unique<flvr::theatre::Consumer>(*ep,gpu.device.get());
                        generation=ep->generation;
                    }
                    if(consumer)native=consumer->poll();
                }catch(const std::exception& ex){
                    std::cout<<"Native theatre source deferred: "<<ex.what()<<"\n"<<std::flush;
                    if(displayed.texture && haveImage){screen.hide();haveImage=false;}
                    displayed={};consumer.reset();generation.clear();
                    discovery->cancel(request);request=0;retryNative=now+2s;lastNative=Clock::time_point::min();
                }
            }
            if(native.texture){
                screen.present(native.texture.Get());
                displayed=std::move(native);discovery->shown(request,displayed.serial,generation);
                if(!haveImage||lastNative==Clock::time_point::min())
                    std::cout<<"SteamVR displayed native game primary texture, Present "<<displayed.serial<<".\n"<<std::flush;
                haveImage=true;lastNative=now;capture.reset();
                if(verify){Sleep(500);return 0;}
            }else if(lastNative==Clock::time_point::min()||now-lastNative>900ms){
                if(displayed.texture){screen.hide();displayed={};haveImage=false;discovery->shown(request,0);}
                if(wgcSupported && owned_window(hwnd,gamePid) && now>=retryWgc)try{
                    if(!capture)capture.emplace(hwnd,gpu);
                    if(auto* frame=capture->next()){
                        screen.present(frame);
                        if(!haveImage)std::cout<<"SteamVR accepted the game window texture and ShowOverlay.\n"<<std::flush;
                        haveImage=true;
                        if(verify){Sleep(500);return 0;}
                    }
                }catch(const winrt::hresult_error&){
                    capture.reset();retryWgc=now+2s;
                    if(haveImage){screen.hide();haveImage=false;}
                }
            }
        }
        Sleep(1);
    }
    return verify ? 1 : 0;
} catch (const winrt::hresult_error& e) {
    std::wcerr << L"Windows error 0x" << std::hex << static_cast<unsigned>(e.code().value)
               << L" " << e.message().c_str() << L"\n";
    return 1;
} catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << "\n";
    return 1;
}
