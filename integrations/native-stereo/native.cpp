// SPDX-License-Identifier: GPL-3.0-or-later
#include <IPluginInterface.hpp>
#include <Glacier/ZGameLoopManager.hpp>
#include <Glacier/ZPlayer.hpp>
#include <Glacier/ZScene.hpp>
#include <Glacier/ZCamera.hpp>
#include "array_output.hpp"
#include "presentation_signal.hpp"
#include "pair_sample.hpp"
#include "pair_capture.hpp"
#include "scene_activity.hpp"
#include "completed_slot.hpp"
#include "eye_slots.hpp"
#include "frame_pacing.hpp"
#include <chrono>
#include <limits>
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
struct CameraRegistry {
    Byte* registry;
    CRITICAL_SECTION* lock{};
    explicit CameraRegistry(Byte* base) : registry(field<Byte*>(base,0x5fc85d0)) {
        if (!registry) return;
        auto mutex = reinterpret_cast<CRITICAL_SECTION*>(registry + 8);
        if (TryEnterCriticalSection(mutex)) lock = mutex;
    }
    ~CameraRegistry() { if (lock) LeaveCriticalSection(lock); }
    bool contains(Byte* node) const {
        if (!lock || !node) return false;
        const auto first = field<void**>(registry,0xb0), last = field<void**>(registry,0xb8);
        return first && last && std::find(first,last,node) != last;
    }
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
    flvr::CompletedSlot history;
    int oldMode{};
    Byte oldCapability{}, oldPresent{};
    float oldIpd{}, oldScale{};
    flvr::EyeSlots checkedNodes{};
    float checkedBaseline{};
    Byte* manager() const { return base + 0x5e1a900; }
    Byte* device() const {
        auto p = field<Byte*>(base, 0x5fbdcc8);
        return p && field<Byte*>(p, 0) == base + 0x2e79510 ? p : nullptr;
    }
    void set_mode(int value) const {
        using SetMode = void(*)(Byte*, int);
        reinterpret_cast<SetMode>(base + 0x7f7a60)(manager(), value);
    }
    bool checkCameraOrigins(Byte* p) {
        const auto nodes = eyes(true);
        if (!flvr::both_eyes(nodes)) { checkedNodes = {}; return false; }
        if (nodes == checkedNodes) return true;
        CameraRegistry registry(base);
        if (!registry.lock || nodes != eyes(true)) return false;
        const auto world = field<Byte*>(base,0x5e27248);
        if (!world) return false;
        const float* origins[2]{};
        for (size_t i = 0; i < nodes.size(); ++i) {
            auto node = static_cast<Byte*>(nodes[i]);
            // Check membership under the same registry lock as the game's
            // node constructor and destructor before dereferencing the node.
            if (!registry.contains(node) || field<Byte*>(node,0) != base + 0x2e6d008 ||
                !(field<Byte>(node,0x2cc) & 2)) return false;
            const auto index = field<int>(node,0x20);
            if (index < 0) return false;
            origins[i] = reinterpret_cast<float*>(world + size_t(index) * 64 + 0x18);
        }
        float delta[3];
        for (int axis = 0; axis < 3; ++axis) delta[axis] = origins[1][axis] - origins[0][axis];
        const float baseline = std::hypot(delta[0],delta[1],delta[2]);
        if (!(std::abs(baseline - field<float>(p,0x14)) < 0.008f)) return false;
        checkedBaseline = baseline;
        checkedNodes = nodes;
        return true;
    }
public:
    bool prepareNodes(const flvr::EyeSlots& entities, bool owned) {
        const auto p = device();
        if (!p || !flvr::both_eyes(entities) || entities != eyes()) return false;
        CameraRegistry registry(base);
        if (!registry.lock) return false;
        flvr::EyeSlots nodes{};
        for (size_t i = 0; i < nodes.size(); ++i) {
            auto entity = static_cast<Byte*>(entities[i]);
            if (field<Byte*>(entity,0) != base + 0x2e4b730 || field<unsigned>(entity,0x228) != i)
                return false;
            auto node = field<Byte*>(entity,0xc0);
            if (!registry.contains(node) || field<Byte*>(node,0) != base + 0x2e6d008 ||
                field<Byte*>(node,0x10) != entity || field<Byte>(node,0x2e) != 6 ||
                !(field<Byte>(node,0x2cc) & 2)) return false;
            nodes[i] = node;
        }
        if (entities != eyes()) return false;
        const auto action = flvr::graph_registration(nodes,eyes(true),owned);
        if (action == flvr::GraphRegistration::Reuse) return true;
        if (action == flvr::GraphRegistration::Wait) return false;
        if (field<Byte>(p,0x2a9) || field<Byte>(p,0x780) || field<int>(p,0x468) != 3)
            return false;
        // Publish the complete pair only into an empty, dormant device.
        // Node destruction clears its own registration by identity at 0xDABD94/BC.
        return flvr::publish_empty_nodes(p + 0x1f0,nodes);
    }
    float baseline() const { return checkedBaseline; }
    bool owned() const { return owner != nullptr; }
    flvr::EyeSlots eyes(bool graph = false) const {
        const auto p = device();
        if (!p) return {};
        const size_t offset = graph ? 0x1f0 : 0x180;
        return {field<void*>(p,offset),field<void*>(p,offset + sizeof(void*))};
    }
    void preserveNewEyes(const flvr::EyeSlots& ownedEyes, const flvr::EyeSlots& before) const {
        const auto p = device();
        if (!p) return;
        auto after = eyes();
        for (unsigned eye = 0; eye < after.size(); ++eye) {
            if (auto replacement = flvr::displaced_eye(ownedEyes[eye],before[eye],after[eye])) {
                // The game's registration entry takes this live ZVRCameraEntity
                // and selects its slot using its authored EEye property.
                using Register = void(*)(Byte*, void*);
                reinterpret_cast<Register>(base + 0xf0fe50)(p,replacement);
            }
        }
    }
    bool deviceAvailable() const { return device() != nullptr; }
    bool start(float ipd, uint32_t width, uint32_t height, const flvr::EyeSlots& entities) {
        auto p = device();
        if (!p || owner || !std::isfinite(ipd) || ipd < 0.04f || ipd > 0.09f ||
            !prepareNodes(entities,false)) return false;
        // The native dummy target constructor scales a 1500 x 1600 base size.
        // Cover the runtime recommendation on both axes without downsampling.
        const float scale = std::max({1.f, width / 1500.f, height / 1600.f});
        if (!width || !height || 1600.f * scale > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION) return false;
        {
            Critical critical(p);
            if (field<Byte>(p, 0x2a9) || field<Byte>(p, 0x780) || field<int>(p, 0x468) != 3)
                return false;
            if (!history.arm(field<int>(p, 0x784))) return false;
            oldIpd = field<float>(p, 0x14);
            oldScale = field<float>(p, 0x178);
            oldCapability = field<Byte>(manager(), 0x8c);
            oldPresent = field<Byte>(p, 0x780);
            oldMode = field<int>(manager(), 0x88);
            owner = p;
            checkedNodes = {};
            checkedBaseline = 0;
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
    std::optional<Frame> completed() {
        auto p = device();
        if (!p || p != owner || !checkCameraOrigins(p)) return {};
        Critical critical(p);
        if (!field<Byte>(p,0x2a9) || !field<Byte*>(p,0x4b8) || field<int>(p,0x1e0) != 1 ||
            eyes(true) != checkedNodes)
            return {};
        // The dummy device writes its view-space eye origins at +0x80 and +0xa0.
        const float leftX = field<float>(p,0x80), rightX = field<float>(p,0xa0);
        const float ipd = field<float>(p,0x14);
        if (!(std::abs((rightX - leftX) - ipd) < 0.002f)) return {};
        auto targets = field<Byte*>(p,0x200);
        int next = field<int>(p,0x784);
        if (!targets || field<Byte*>(targets,0) != base + 0x2e794a8 || (next != 0 && next != 1)) return {};
        // Resolve schedules a callback that clears its transient +0x750 flag.
        // The index flip survives that callback and both SDK presentation hooks.
        auto finished = history.observe(next);
        if (!finished) return {};
        const int slot = *finished;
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
    flvr::FramePacing pacing;
    std::atomic<int64_t> previousGameTime{(std::numeric_limits<int64_t>::min)()};
    std::atomic<uint64_t> advancingUpdates{};
    vr::Compositor_CumulativeStats windowStats{};
    bool firstPair{};
    bool captureDown{}, captureRequested{};
    std::future<std::filesystem::path> capture;
    uint64_t lastProbeMs{};
    ZEntityRef ownedRig{};
    flvr::EyeSlots ownedEyes{};
    uint64_t rigWaitStarted{};
    std::unique_ptr<flvr::SceneOutput> scene;
    std::unique_ptr<flvr::ArrayOutput> arrays;
    void hide() { if (signal) ResetEvent(signal); }
    void collectCapture(bool wait = false) {
        if (!capture.valid() || (!wait && capture.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) return;
        try {
            const auto path = capture.get();
            log("Saved both submitted eyes and frame.json under LocalAppData/FirstLightVR/captures/" +
                path.filename().string());
        } catch (const std::exception& error) {
            log(std::string("Screenshot save failed: ") + error.what());
        }
    }
    void captureAccepted(const flvr::StereoPair& pair, ID3D12CommandQueue* queue, int slot, uint64_t update) {
        if (!captureRequested) return;
        captureRequested = false;
        try {
            capture = flvr::capture_submitted_pair(pair,queue,slot,flvr::private_capture_folder(),
                flvr::PairObservation{update,engine.baseline()*1000.f});
        } catch (const std::exception& error) {
            log(std::string("Screenshot readback failed: ") + error.what());
        }
    }
    void releaseRig() {
        rigWaitStarted = 0;
        if (!ownedRig.m_pObj) { ownedEyes = {}; return; }
        const auto metadata = SDK()->Globals()->EntitySlotMetadata;
        if (metadata && *metadata && ownedRig) {
            const auto before = engine.eyes();
            SDK()->Functions()->ZEntityManager_DeleteEntity->Call(SDK()->Globals()->EntityManager,ownedRig);
            engine.preserveNewEyes(ownedEyes,before);
        }
        ownedRig = {};
        ownedEyes = {};
    }
    bool prepareRig() {
        const auto now = GetTickCount64();
        if (!rigWaitStarted) rigWaitStarted = now;
        const auto logical = engine.eyes();
        const bool owned = ownedRig.m_pObj != nullptr;
        if (flvr::both_eyes(logical) && engine.prepareNodes(owned ? ownedEyes : logical,owned)) return true;
        if (now - rigWaitStarted >= 15000) {
            log("Native eye entities or their scene graph nodes did not register within 15 seconds. Returning to theatre.");
            requested = false;
            stop();
            return false;
        }
        if (!engine.deviceAvailable() || ownedRig.m_pObj || !flvr::no_eyes(logical) ||
            !flvr::no_eyes(engine.eyes(true))) return false;
        TEntityRef<ZCameraEntity> mainCamera;
        auto globals = SDK()->Globals();
        auto functions = SDK()->Functions();
        functions->ZCameraManagerMain_GetActiveMainCamera->Call(globals->CameraManagerMain,mainCamera);
        if (!mainCamera || !globals->EntityManager->m_pSceneContext || !*globals->ResourceContainer) return false;
        constexpr ZRuntimeResourceID rigId{0x01e992b4cd1dd5c8ULL};
        TResourcePtr<IEntityFactory> factory;
        globals->ResourceManager->LoadResource(factory,rigId);
        auto blueprint = factory ? factory.GetResource()->GetBlueprint() : nullptr;
        constexpr std::array<uint64_t,2> ids{0xbc224cbaf5a866dbULL,0xfc6cbba1dda876c8ULL};
        if (!blueprint || blueprint->GetSubEntityIndex(ids[0]) != 0 ||
            blueprint->GetSubEntityIndex(ids[1]) != 1) {
            log("The Retail two-eye camera template is unavailable or its blueprint differs. Returning to theatre.");
            requested = false;
            stop();
            return false;
        }
        // Loading a resource can run engine callbacks. Recheck both slots before creation.
        if (!flvr::no_eyes(engine.eyes()) || !flvr::no_eyes(engine.eyes(true))) return false;
        SEntityCreateInfo info;
        functions->SEntityCreateInfo_SEntityCreateInfo->Call(&info,ZString(),factory,mainCamera.m_entityRef,-1);
        functions->ZEntityManager_NewEntity->Call(globals->EntityManager,ownedRig,info);
        if (!ownedRig) {
            log("Could not create the two-eye camera template. Returning to theatre.");
            requested = false;
            stop();
            return false;
        }
        for (int i = 0; i < 2; ++i) {
            ZEntityRef child(blueprint->GetSubEntity(ownedRig.m_pObj,i));
            if (child) ownedEyes[i] = child.GetEntity();
        }
        if (!flvr::both_eyes(ownedEyes)) {
            requested = false;
            stop();
            return false;
        }
        log("Created Retail left/right cameras under the active game camera.");
        return false;
    }
    void stop() {
        captureRequested = false;
        hide();
        engine.stop();
        scene.reset();
        if (vrSession) vr::VR_Shutdown();
        vrSession = false;
        arrays.reset();
        releaseRig();
    }
    static HookResult<void> onClear(void* context, Hook<void(ZEntitySceneContext*,bool)>*, ZEntitySceneContext*,bool) {
        auto& self = *static_cast<NativeStereo*>(context);
        std::lock_guard lock(self.gate);
        self.activity.notify("GameplayStop");
        self.stop();
        return HookAction::Continue{};
    }
    void update(const SGameUpdateEvent& event) {
        const auto current = static_cast<int64_t>(event.m_GameTimeCurrent);
        if (static_cast<int64_t>(event.m_GameTimeDelta) > 0 &&
            previousGameTime.exchange(current,std::memory_order_relaxed) != current)
            advancingUpdates.fetch_add(1,std::memory_order_relaxed);
        std::unique_lock lock(gate, std::try_to_lock);
        if (!lock.owns_lock()) return;
        collectCapture();
        const bool captureChord = (GetAsyncKeyState(VK_F7) & 0x8000) &&
            (GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000);
        if (captureChord && !captureDown && scene && !capture.valid()) {
            DWORD foreground{};
            GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
            if (foreground == GetCurrentProcessId()) captureRequested = true;
        }
        captureDown = captureChord;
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
        auto globals = SDK()->Globals();
        const auto context = static_cast<ZEntitySceneContext*>(globals->EntityManager->m_pSceneContext);
        const bool playing = requested && context && context->m_LoadingStage == ESceneLoadingStage::eLoading_ScenePlaying;
        const auto data = globals->LocalPlayerData;
        const auto metadata = globals->EntitySlotMetadata;
        const bool character = playing && data && metadata && *metadata && data->m_pCharacterImpl && data->m_pCharacterImpl->m_pCharacter;
        const bool gameplay = activity.gameplay(playing,character,static_cast<int64_t>(event.m_GameTimeDelta) > 0);
        if (!requested || !gameplay) {
            if (vrSession || engine.owned() || rigWaitStarted) stop();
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
        if (!rigWaitStarted && !vr::VR_IsHmdPresent()) { requested = false; log("SteamVR reported no headset."); return; }
        if (!prepareRig()) return;
        const auto sceneEyes = engine.eyes();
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
        if (!engine.start(ipd,width,height,sceneEyes)) {
            stop(); requested = false; log("Native eye registrations, device or headset IPD unavailable."); return;
        }
        scene = std::make_unique<flvr::SceneOutput>(*sys,*vr::VRCompositor());
        firstPair = true;
        lastProbeMs = 0;
        lastGoodMs = lastNoticeMs = GetTickCount64();
        pacing.reset();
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
        auto g=SDK()->Globals();
        auto hooks=SDK()->Hooks();
        if (!g || !f || !hooks || !hooks->ZEntitySceneContext_ClearScene ||
            !g->CameraManagerMain || !g->EntityManager || !g->ResourceManager || !g->ResourceContainer ||
            !f->ZEntityManager_NewEntity || !f->ZEntityManager_NewEntity->Exists() ||
            !f->ZEntityManager_DeleteEntity || !f->ZEntityManager_DeleteEntity->Exists() ||
            !f->SEntityCreateInfo_SEntityCreateInfo || !f->SEntityCreateInfo_SEntityCreateInfo->Exists() ||
            !f->ZResourceManager_UninstallResource || !f->ZResourceManager_UninstallResource->Exists() ||
            !f->ZCameraManagerMain_GetActiveMainCamera || !f->ZCameraManagerMain_GetActiveMainCamera->Exists()) {
            log("The SDK camera factory or scene lifecycle interfaces are unavailable."); return;
        }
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
        hooks->ZEntitySceneContext_ClearScene->AddDetour(this,onClear);
        sceneListeners(true);
        registered = true;
        log("Build 1.4.0.0 matched. F9 arms stereo. Start the theatre companion for menus.");
    }
    // The SDK invokes both hooks before DXGI Present. DirectXTK runs even when
    // the user hides ImGui, and the native slot history deduplicates the two callbacks.
    void OnDraw2D(zknt::IDirectXTKRenderer*) override { present(); }
    void OnDrawUI(zknt::IImGuiRenderer*, bool) override { present(); }
    void present() {
        std::unique_lock lock(gate, std::try_to_lock);
        if (!lock.owns_lock() || !scene || failed.load()) return;
        try {
            auto frame = engine.completed();
            if (!frame) return;
            const auto updateAtObservation = advancingUpdates.load(std::memory_order_relaxed);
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
                captureAccepted(pair,frame->queue.Get(),frame->slot,updateAtObservation);
            } catch (...) { arrays->finish(); throw; }
            arrays->finish();
            if (firstPair) {
                auto desc = frame->image->GetDesc();
                log("First resolved two-slice frame accepted by SteamVR: " + std::to_string(desc.Width) + "x" +
                    std::to_string(desc.Height) + " per eye, source slot " + std::to_string(frame->slot) +
                    ", render camera baseline " + std::to_string(engine.baseline() * 1000.f) + " mm.");
                firstPair = false;
            }
            lastGoodMs = GetTickCount64();
            SetEvent(signal);
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch();
            if (!pacing.started()) {
                windowStats = {};
                vr::VRCompositor()->GetCumulativeStats(&windowStats,sizeof(windowStats));
            }
            auto report = pacing.observe(std::chrono::duration<double>(stamp).count(),
                                         updateAtObservation);
            if (report) {
                std::string timing = "Accepted eye pairs/s " + std::to_string(report->pairsPerSecond) +
                    ", advancing game updates/s " + std::to_string(report->updatesPerSecond) +
                    ", pairs with a newly observed update " + std::to_string(report->pairsWithNewUpdate) +
                    "/" + std::to_string(report->intervals) +
                    ", submission interval ms (p95/p99/max) " + std::to_string(report->p95ms) + "/" +
                    std::to_string(report->p99ms) + "/" + std::to_string(report->maxMs);
                vr::Compositor_CumulativeStats current{};
                vr::VRCompositor()->GetCumulativeStats(&current,sizeof(current));
                if (current.m_nPid == GetCurrentProcessId() && windowStats.m_nPid == current.m_nPid &&
                    current.m_nNumDroppedFrames >= windowStats.m_nNumDroppedFrames &&
                    current.m_nNumReprojectedFrames >= windowStats.m_nNumReprojectedFrames &&
                    current.m_nNumFramePresents >= windowStats.m_nNumFramePresents) {
                    timing += ", SteamVR window presents/reprojected/dropped " +
                        std::to_string(current.m_nNumFramePresents - windowStats.m_nNumFramePresents) + "/" +
                        std::to_string(current.m_nNumReprojectedFrames - windowStats.m_nNumReprojectedFrames) + "/" +
                        std::to_string(current.m_nNumDroppedFrames - windowStats.m_nNumDroppedFrames);
                } else timing += ", SteamVR window counters unavailable";
                windowStats = current;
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
            }
        } catch (const std::exception& ex) {
            hide(); failed = true; log(std::string("Stereo stopped: ") + ex.what());
        }
    }
    ~NativeStereo() override {
        if (registered) {
            SDK()->Hooks()->ZEntitySceneContext_ClearScene->RemoveDetoursWithContext(this);
            sceneListeners(false);
            ZMemberDelegate<NativeStereo,void(const SGameUpdateEvent&)> tick(this,&NativeStereo::update);
            SDK()->Globals()->GameLoopManager->UnregisterFrameUpdate(tick,1,EUpdateMode::eUpdateAlways);
        }
        std::lock_guard lock(gate);
        stop();
        collectCapture(true);
        if (signal) CloseHandle(signal);
    }
};
}
DEFINE_ZKNT_PLUGIN(NativeStereo)
