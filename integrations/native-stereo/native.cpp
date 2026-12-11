// SPDX-License-Identifier: GPL-3.0-or-later
#include <IPluginInterface.hpp>
#include <Glacier/ZGameLoopManager.hpp>
#include <Glacier/ZPlayer.hpp>
#include "array_output.hpp"
#include "presentation_signal.hpp"
#include "pair_sample.hpp"
#include "scene_activity.hpp"
#include <wincrypt.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <mutex>
#include <string>

namespace {
using Byte = unsigned char;
using Microsoft::WRL::ComPtr;
template<class T> T& field(Byte* p, size_t offset) {
    return *reinterpret_cast<T*>(p + offset);
}
void log(const std::string& message) {
    SDK()->Log(spdlog::level::info, "[FirstLightNativeStereo] " + message);
}

bool supported_image() {
    wchar_t path[32768]{};
    const auto length = GetModuleFileNameW(nullptr, path, 32768);
    if (!length || length == 32768) return false;
    auto file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    HANDLE map{};
    if (GetFileSizeEx(file, &size) && size.QuadPart == 66096008)
        map = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    CloseHandle(file);
    if (!map) return false;
    auto bytes = static_cast<const BYTE*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0));
    std::array<BYTE, 32> hash{};
    DWORD count = static_cast<DWORD>(hash.size());
    const bool ok = bytes && CryptHashCertificate2(L"SHA256", 0, nullptr, bytes,
            static_cast<DWORD>(size.QuadPart), hash.data(), &count);
    if (bytes) UnmapViewOfFile(bytes);
    CloseHandle(map);
    constexpr std::array<BYTE,32> expected{0xf1,0xfe,0xa9,0xff,0x7b,0xb4,0xf5,0xb8,
        0xe3,0x74,0xe6,0x88,0xb2,0x4a,0x66,0xca,0xb4,0x65,0x5e,0x4a,0xcd,0xc3,0xc8,0x6b,
        0xca,0x42,0x05,0xe4,0xb0,0xc2,0x10,0x6b};
    return ok && hash == expected;
}

struct Critical {
    CRITICAL_SECTION* lock;
    explicit Critical(Byte* dev) : lock(reinterpret_cast<CRITICAL_SECTION*>(dev + 0x470)) { EnterCriticalSection(lock); }
    ~Critical() { LeaveCriticalSection(lock); }
};
struct Frame {
    ComPtr<ID3D12Resource> image;
    ComPtr<ID3D12CommandQueue> queue;
    D3D12_BARRIER_LAYOUT layout;
    int slot;
};
class Engine {
    Byte* const base = reinterpret_cast<Byte*>(GetModuleHandleW(nullptr));
    Byte* owner{};
    int oldMode{};
    Byte oldCapability{}, oldPresent{};
    float oldIpd{}, oldScale{};
    Byte* manager() const { return base + 0x5e1a900; }
    Byte* device() const {
        auto p = field<Byte*>(base, 0x5fbdcc8);
        return p && field<Byte*>(p, 0) == base + 0x2e79510 ? p : nullptr;
    }
    void set_mode(int value) const {
        using SetMode = void(*)(Byte*, int);
        reinterpret_cast<SetMode>(base + 0x7f7a60)(manager(), value);
    }
public:
    bool owned() const { return owner != nullptr; }
    bool start(float ipd, uint32_t width, uint32_t height) {
        auto p = device();
        if (!p || owner || !std::isfinite(ipd) || ipd < 0.04f || ipd > 0.09f) return false;
        // The native dummy target constructor scales a 1500 x 1600 base size.
        // Cover the runtime recommendation on both axes without downsampling.
        const float scale = std::max({1.f, width / 1500.f, height / 1600.f});
        if (!width || !height || 1600.f * scale > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION) return false;
        {
            Critical critical(p);
            if (field<Byte>(p, 0x2a9) || field<Byte>(p, 0x780) || field<int>(p, 0x468) != 3)
                return false;
            oldIpd = field<float>(p, 0x14);
            oldScale = field<float>(p, 0x178);
            oldCapability = field<Byte>(manager(), 0x8c);
            oldPresent = field<Byte>(p, 0x780);
            oldMode = field<int>(manager(), 0x88);
            owner = p;
            field<float>(p, 0x14) = ipd;
            field<float>(p, 0x178) = scale;
            field<Byte>(p, 0x780) = 1;
            field<Byte>(manager(), 0x8c) = 1;
        }
        set_mode(1);
        return true;
    }
    void stop() {
        if (!owner) return;
        auto p = device();
        if (p == owner) {
            {
                Critical critical(p);
                field<Byte>(manager(), 0x8c) = oldCapability;
                field<Byte>(p, 0x780) = oldPresent;
                field<float>(p, 0x14) = oldIpd;
                field<float>(p, 0x178) = oldScale;
            }
            set_mode(oldMode);
        }
        owner = nullptr;
    }
    std::optional<Frame> completed() const {
        auto p = device();
        if (!p || p != owner) return {};
        Critical critical(p);
        if (!field<Byte>(p,0x2a9) || !field<Byte>(p,0x750) || field<int>(p,0x1e0) != 1)
            return {};
        // The dummy device writes its view-space eye origins at +0x80 and +0xa0.
        const float leftX = field<float>(p,0x80), rightX = field<float>(p,0xa0);
        const float ipd = field<float>(p,0x14);
        if (!(std::abs((rightX - leftX) - ipd) < 0.002f)) return {};
        auto targets = field<Byte*>(p,0x200);
        int next = field<int>(p,0x784);
        if (!targets || field<Byte*>(targets,0) != base + 0x2e794a8 || (next != 0 && next != 1)) return {};
        int slot = 1 - next; // OnFrameEnd resolves, then swaps the index.
        auto wrapper = field<Byte*>(targets,0x10 + sizeof(void*)*slot);
        auto renderer = field<Byte*>(base,0x5e25b88);
        if (!renderer || !wrapper) return {};
        Frame f;
        f.image = field<ID3D12Resource*>(wrapper,8);
        f.queue = field<ID3D12CommandQueue*>(renderer,0x4aaf6b0);
        if (!f.image || !f.queue || f.queue->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT) return {};
        auto desc = f.image->GetDesc();
        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || desc.DepthOrArraySize != 2 ||
            desc.MipLevels != 1 || desc.SampleDesc.Count != 1 ||
            (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM && desc.Format != DXGI_FORMAT_R8G8B8A8_TYPELESS &&
             desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)) return {};
        auto first = field<const int*>(wrapper,0x18);
        auto last = field<const int*>(wrapper,0x20);
        int layout = field<int>(wrapper,0x14);
        if (first != last) {
            if (!first || reinterpret_cast<uintptr_t>(last) - reinterpret_cast<uintptr_t>(first) != 2*sizeof(int) ||
                first[0] != first[1]) return {};
            layout = first[0];
        }
        if (layout != D3D12_BARRIER_LAYOUT_COMMON && layout != D3D12_BARRIER_LAYOUT_RENDER_TARGET &&
            layout != D3D12_BARRIER_LAYOUT_SHADER_RESOURCE && layout != D3D12_BARRIER_LAYOUT_COPY_SOURCE) return {};
        f.layout = static_cast<D3D12_BARRIER_LAYOUT>(layout);
        f.slot = slot;
        return f;
    }
};

class NativeStereo final : public zknt::IPluginInterface {
    Engine engine;
    std::mutex gate;
    HANDLE signal{};
    bool registered{}, requested{}, keyDown{}, vrSession{};
    std::atomic_bool failed{false};
    flvr::SceneActivity activity;
    void onSceneEvent(const ZString& name) { activity.notify(name.c_str()); }
    void sceneListeners(bool add) {
        auto base = reinterpret_cast<Byte*>(GetModuleHandleW(nullptr));
        // These statically allocated game strings outlive SDK hot unloads.
        constexpr uintptr_t names[]{0x2d3f8a8,0x2d3f8b8,0x2d01d60,0x2d01d58,0x2d3f848,0x2cc8970};
        using Listener = ZDelegate<void(const ZString&)>;
        using Subscribe = void(*)(ZGameLoopManager*,const ZString&,const Listener&,int);
        using Unsubscribe = void(*)(ZGameLoopManager*,const ZString&,const Listener&);
        ZMemberDelegate<NativeStereo,void(const ZString&)> callback(this,&NativeStereo::onSceneEvent);
        auto manager = SDK()->Globals()->GameLoopManager;
        for (const auto rva : names) {
            const ZString name(std::string_view(reinterpret_cast<const char*>(base + rva)));
            if (add) reinterpret_cast<Subscribe>(base + 0x7bfea0)(manager,name,callback,0x11);
            else reinterpret_cast<Unsubscribe>(base + 0x7c0100)(manager,name,callback);
        }
    }
    // Local observation serial for an engine ping-pong slot flip. Both eyes come from
    // one resolved resource. The engine simulation tick is not read here.
    uint64_t frameId{}, lastGoodMs{}, lastNoticeMs{};
    uint64_t timingStartMs{}, acceptedPairs{};
    bool firstPair{};
    uint64_t lastProbeMs{};
    int lastSlot{-1};
    std::unique_ptr<flvr::SceneOutput> scene;
    std::unique_ptr<flvr::ArrayOutput> arrays;
    void hide() { if (signal) ResetEvent(signal); }
    void stop() {
        hide();
        engine.stop();
        scene.reset();
        if (vrSession) vr::VR_Shutdown();
        vrSession = false;
        arrays.reset();
        lastSlot = -1;
    }
    void update(const SGameUpdateEvent& event) {
        std::unique_lock lock(gate, std::try_to_lock);
        if (!lock.owns_lock()) return;
        const bool down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
        if (down && !keyDown) {
            DWORD fg{}; GetWindowThreadProcessId(GetForegroundWindow(), &fg);
            if (fg == GetCurrentProcessId()) {
                requested = !requested;
                log(requested ? "Stereo armed for gameplay." : "Stereo disabled.");
            }
        }
        keyDown = down;
        if (failed.exchange(false)) requested = false;
        auto data = SDK()->Globals()->LocalPlayerData;
        auto metadata = SDK()->Globals()->EntitySlotMetadata;
        const bool character = data && metadata && *metadata && data->m_pCharacterImpl && data->m_pCharacterImpl->m_pCharacter;
        const bool gameplay = activity.gameplay(character, static_cast<int64_t>(event.m_GameTimeDelta) > 0);
        if (!requested || !gameplay) {
            if (vrSession || engine.owned()) stop();
            return;
        }
        if (engine.owned()) {
            const auto now = GetTickCount64();
            if (now - lastGoodMs > 15000) {
                requested = false;
                log("No fresh two-eye submission for 15 seconds. Restoring the native renderer. Check SDK presentation callbacks and SteamVR tracking.");
                stop();
            } else if (now - lastGoodMs > 3000 && now - lastNoticeMs > 5000) {
                lastNoticeMs = now;
                log("Waiting for both native eye origins, the resolved RGBA array and headset tracking.");
            }
            return;
        }
        if (!vr::VR_IsHmdPresent()) { requested = false; log("SteamVR reported no headset."); return; }
        vr::EVRInitError err{};
        auto sys = vr::VR_Init(&err, vr::VRApplication_Scene);
        vrSession = err == vr::VRInitError_None && sys;
        if (!vrSession || !vr::VRCompositor()) {
            stop(); requested = false; log("SteamVR scene initialization failed."); return;
        }
        const auto left = sys->GetEyeToHeadTransform(vr::Eye_Left);
        const auto right = sys->GetEyeToHeadTransform(vr::Eye_Right);
        float ipd = right.m[0][3] - left.m[0][3];
        uint32_t width{}, height{};
        sys->GetRecommendedRenderTargetSize(&width,&height);
        if (!engine.start(ipd,width,height)) { stop(); requested = false; log("Native device or headset IPD unavailable."); return; }
        scene = std::make_unique<flvr::SceneOutput>(*sys,*vr::VRCompositor());
        firstPair = true;
        lastProbeMs = 0;
        lastGoodMs = lastNoticeMs = timingStartMs = GetTickCount64();
        acceptedPairs = 0;
        vr::ETrackedPropertyError propError{};
        const auto hz = sys->GetFloatTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd,
            vr::Prop_DisplayFrequency_Float,&propError);
        if (propError == vr::TrackedProp_Success) log("Headset display frequency " + std::to_string(hz) + " Hz.");
        else log("SteamVR did not report a headset display frequency.");
        log("Requested native stereo. SteamVR recommended " + std::to_string(width) + "x" +
            std::to_string(height) + " per eye; IPD " + std::to_string(ipd * 1000.f) + " mm.");
    }
public:
    void OnEngineInitialized() override {
        if (registered) return;
        if (!supported_image()) { log("Unsupported executable SHA-256. Native adapter inactive."); return; }
        auto f=SDK()->Functions();
        auto base = reinterpret_cast<Byte*>(GetModuleHandleW(nullptr));
        if (reinterpret_cast<Byte*>(SDK()->Globals()->GameLoopManager) != base + 0x5e1acc0 ||
            !SDK()->Globals()->GameLoopManager->m_pFrameUpdates ||
            !SDK()->Globals()->LocalPlayerData || !SDK()->Globals()->EntitySlotMetadata ||
            !f->ZUpdateEventContainer_AddDelegate ||
            !f->ZUpdateEventContainer_AddDelegate->Exists() || !f->ZUpdateEventContainer_RemoveDelegate ||
            !f->ZUpdateEventContainer_RemoveDelegate->Exists()) { log("SDK frame delegate unavailable."); return; }
        auto name = flvr::presentation_event_name(GetCurrentProcessId());
        signal = CreateEventW(nullptr,TRUE,FALSE,name.c_str());
        if (!signal) return;
        ZMemberDelegate<NativeStereo,void(const SGameUpdateEvent&)> tick(this,&NativeStereo::update);
        SDK()->Globals()->GameLoopManager->RegisterFrameUpdate(tick,1,EUpdateMode::eUpdateAlways);
        sceneListeners(true);
        registered = true;
        log("Build 1.4.0.0 matched. F9 arms stereo. Start the theatre companion for menus.");
    }
    // The SDK invokes both hooks before DXGI Present. DirectXTK runs even when
    // the user hides ImGui, and lastSlot deduplicates the two callbacks.
    void OnDraw2D(zknt::IDirectXTKRenderer*) override { present(); }
    void OnDrawUI(zknt::IImGuiRenderer*, bool) override { present(); }
    void present() {
        std::unique_lock lock(gate, std::try_to_lock);
        if (!lock.owns_lock() || !scene || failed.load()) return;
        try {
            auto frame = engine.completed();
            if (!frame) { hide(); return; }
            if (frame->slot == lastSlot) return;
            lastSlot = frame->slot;
            const auto now = GetTickCount64();
            if (firstPair && lastProbeMs && now - lastProbeMs < 1000) return;
            if (!arrays) arrays = std::make_unique<flvr::ArrayOutput>(frame->queue.Get());
            flvr::Views views{};
            if (!scene->begin(++frameId,0.05f,1000.f,views)) { hide(); return; }
            auto pair = arrays->copy_layout(frame->image.Get(),frame->layout,frameId);
            try {
                if (firstPair) {
                    lastProbeMs = now;
                    const auto sample = flvr::sample_pair(pair,frame->queue.Get());
                    log("Eye pixel sample: " + std::to_string(sample.samples) + " pixels, " +
                        std::to_string(sample.different) + " differ; left/right range " +
                        std::to_string(sample.leftRange) + "/" + std::to_string(sample.rightRange) + ".");
                    if (!sample.usable()) { arrays->finish(); hide(); return; }
                }
                scene->submit(pair,frame->queue.Get(),vr::ColorSpace_Gamma);
            } catch (...) { arrays->finish(); throw; }
            arrays->finish();
            if (firstPair) {
                auto desc = frame->image->GetDesc();
                log("First resolved two-slice frame accepted by SteamVR: " + std::to_string(desc.Width) + "x" +
                    std::to_string(desc.Height) + " per eye, source slot " + std::to_string(frame->slot) + ".");
                firstPair = false;
            }
            lastGoodMs = GetTickCount64();
            SetEvent(signal);
            ++acceptedPairs;
            const auto elapsed = lastGoodMs - timingStartMs;
            if (elapsed >= 5000) {
                auto rate = 1000.0 * static_cast<double>(acceptedPairs) / static_cast<double>(elapsed);
                std::string timing = "Accepted new eye pairs/s " + std::to_string(rate);
                vr::Compositor_FrameTiming t{};
                t.m_nSize = sizeof(t);
                if (vr::VRCompositor()->GetFrameTiming(&t,0)) {
                    timing += "; latest SteamVR frame " + std::to_string(t.m_nFrameIndex) +
                        ", total render GPU ms " + std::to_string(t.m_flTotalRenderGpuMs) +
                        ", WaitGetPoses interval ms " + std::to_string(t.m_flClientFrameIntervalMs) +
                        ", this frame presents " + std::to_string(t.m_nNumFramePresents) +
                        ", additional previous-frame scanouts " + std::to_string(t.m_nNumDroppedFrames);
                } else timing += "; latest SteamVR timing unavailable";
                log(timing);
                timingStartMs = lastGoodMs;
                acceptedPairs = 0;
            }
        } catch (const std::exception& ex) {
            hide(); failed = true; log(std::string("Stereo stopped: ") + ex.what());
        }
    }
    ~NativeStereo() override {
        if (registered) {
            sceneListeners(false);
            ZMemberDelegate<NativeStereo,void(const SGameUpdateEvent&)> tick(this,&NativeStereo::update);
            SDK()->Globals()->GameLoopManager->UnregisterFrameUpdate(tick,1,EUpdateMode::eUpdateAlways);
        }
        std::lock_guard lock(gate);
        stop();
        if (signal) CloseHandle(signal);
    }
};
}
DEFINE_ZKNT_PLUGIN(NativeStereo)
