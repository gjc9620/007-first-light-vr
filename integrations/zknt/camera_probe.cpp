// SPDX-License-Identifier: GPL-3.0-or-later
#include <IPluginInterface.hpp>
#include <Glacier/ZCamera.hpp>
#include <Glacier/ZGameLoopManager.hpp>
#include <atomic>
#include <array>
#include <format>

namespace {
// Diagnostic sizes distinguish the two native outputs from the main surface.
// Results are candidates until their final color content has been inspected.
constexpr std::array<unsigned, 2> widths{928, 992};
constexpr unsigned height = 704;
constexpr auto cameraFactory = ResId<"[modules:/zcameraentity.class].entitytype">;
constexpr auto targetFactory = ResId<"[modules:/zrenderdestinationtextureentity.class].entitytype">;

struct Eye {
    ZEntityRef cameraEntity{};
    ZEntityRef targetEntity{};
    ZCameraEntity* camera{};
};

void log(std::string message) {
    SDK()->Log(spdlog::level::info, "[FirstLightCameraProbe] " + message);
}

class CameraProbe final : public zknt::IPluginInterface {
    std::array<Eye, 2> eyes{};
    bool registered{};
    bool keyDown{};
    std::atomic_bool active{};
    std::atomic<unsigned> matched{};
    bool activeOnGameThread{};

    void clear() {
        active.store(false);
        for (auto& eye : eyes) {
            for (ZEntityRef* ref : {&eye.targetEntity, &eye.cameraEntity}) {
                if (*ref) SDK()->Functions()->ZEntityManager_DeleteEntity->Call(SDK()->Globals()->EntityManager, *ref);
                *ref = {};
            }
            eye.camera = nullptr;
        }
        activeOnGameThread = false;
    }

    void position(ZCameraEntity& source, Eye& eye, int index) {
        auto matrix = source.GetObjectToWorldMatrix();
        matrix.Trans += matrix.XAxis * (index ? 0.032f : -0.032f);
        eye.camera->SetObjectToWorldMatrixFromEditor(matrix);
        eye.camera->SetFovYDeg(source.GetFovYDeg());
    }

    bool start(ZCameraEntity& source) {
        for (int i = 0; i < 2; ++i) {
            Eye& eye = eyes[i];
            eye.cameraEntity = ZEntityRef::SpawnEntity(cameraFactory);
            eye.targetEntity = ZEntityRef::SpawnEntity(targetFactory);
            if (!eye.cameraEntity || !eye.targetEntity) return false;
            eye.camera = eye.cameraEntity.QueryInterface<ZCameraEntity>();
            auto* target = eye.targetEntity.QueryInterface<IRenderDestinationEntity>();
            if (!eye.camera || !target) return false;
            position(source, eye, i);
            if (!eye.targetEntity.SetProperty("m_nWidth", widths[i]) ||
                !eye.targetEntity.SetProperty("m_nHeight", height)) return false;
            target->SetSource(eye.cameraEntity);
            if (target->GetSource().m_pObj != eye.cameraEntity.m_pObj) return false;
        }
        matched.store(0);
        activeOnGameThread = true;
        active.store(true);
        log("Bound two native camera entities to separate render destinations. Capturing pass dimensions.");
        return true;
    }

    void update(const SGameUpdateEvent&) {
        const bool pressed = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
        DWORD foregroundProcess{};
        GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
        const bool toggle = pressed && !keyDown && foregroundProcess == GetCurrentProcessId();
        keyDown = pressed;
        if (!activeOnGameThread && !toggle) return;
        const auto* globals = SDK()->Globals();
        if (!*globals->EntitySlotMetadata || !*globals->TypeRegistry || !*globals->MemoryManager) return;
        if (activeOnGameThread && toggle) {
            clear();
            log("Capture stopped. Probe entities released.");
            return;
        }
        TEntityRef<ZCameraEntity> mainCamera{};
        SDK()->Functions()->ZCameraManagerMain_GetActiveMainCamera->Call(SDK()->Globals()->CameraManagerMain, mainCamera);
        if (!mainCamera) {
            if (activeOnGameThread) clear();
            log("No current game camera.");
            return;
        }
        if (!activeOnGameThread) {
            if (!start(*mainCamera.m_pInterfaceRef)) {
                clear();
                log("Camera, destination, size setter or source binding was unavailable.");
            }
            return;
        }
        for (int i = 0; i < 2; ++i) {
            if (!eyes[i].cameraEntity || !eyes[i].targetEntity) {
                clear();
                return;
            }
            position(*mainCamera.m_pInterfaceRef, eyes[i], i);
        }
    }

    static HookResult<void> onPass(void* context, Hook<void(SPassExecution*, int32_t)>*, SPassExecution* pass, int32_t) {
        auto& self = *static_cast<CameraProbe*>(context);
        if (!self.active.load() || self.matched.load() == 3 || !pass || !pass->m_pPassExecutionContext)
            return HookAction::Continue{};
        const auto* node = pass->m_pPassExecutionContext->m_pPassNode;
        if (!node || node->m_RenderTargetCount > 8) return HookAction::Continue{};
        for (unsigned j = 0; j < node->m_RenderTargetCount; ++j) {
            const auto* view = node->m_RenderTargets[j];
            if (!view || !view->m_pTexture || !view->m_pTexture->m_pResource) continue;
            const auto& desc = view->m_pTexture->m_Description;
            if (desc.nHeight != height) continue;
            for (unsigned i = 0; i < widths.size(); ++i) {
                if (desc.nWidth != widths[i]) continue;
                const auto flag = 1u << i;
                if (!(self.matched.fetch_or(flag) & flag)) {
                    log(std::format("Candidate {}x{} at pass '{}', renderer format {}. Inspect in a GPU capture.",
                        widths[i], height, node->m_ShortName ? node->m_ShortName : "(unnamed)", static_cast<int>(desc.eFormat)));
                }
            }
        }
        return HookAction::Continue{};
    }

    static HookResult<void> onClear(void* context, Hook<void(ZEntitySceneContext*, bool)>*, ZEntitySceneContext*, bool) {
        static_cast<CameraProbe*>(context)->clear();
        return HookAction::Continue{};
    }

public:
    void OnEngineInitialized() override {
        if (registered) return;
        auto* g = SDK()->Globals();
        auto* f = SDK()->Functions();
        auto* h = SDK()->Hooks();
        if (!g || !f || !h || !g->GameLoopManager || !g->GameLoopManager->m_pFrameUpdates ||
            !g->EntityManager || !g->ResourceManager || !g->EntitySlotMetadata ||
            !g->TypeRegistry || !g->CameraManagerMain || !g->MemoryManager ||
            !h->SPassExecution_ExecutePass || !h->ZEntitySceneContext_ClearScene ||
            !f->ZCameraManagerMain_GetActiveMainCamera || !f->ZCameraManagerMain_GetActiveMainCamera->Exists() ||
            !f->ZSpatialEntity_UpdateCachedWorldMat || !f->ZSpatialEntity_UpdateCachedWorldMat->Exists() ||
            !f->ZEntityManager_NewEntity || !f->ZEntityManager_NewEntity->Exists() ||
            !f->ZEntityManager_DeleteEntity || !f->ZEntityManager_DeleteEntity->Exists() ||
            !f->SEntityCreateInfo_SEntityCreateInfo || !f->SEntityCreateInfo_SEntityCreateInfo->Exists() ||
            !f->SetPropertyValue || !f->SetPropertyValue->Exists() ||
            !f->ZUpdateEventContainer_AddDelegate || !f->ZUpdateEventContainer_AddDelegate->Exists() ||
            !f->ZUpdateEventContainer_RemoveDelegate || !f->ZUpdateEventContainer_RemoveDelegate->Exists()) {
            log("Required SDK interfaces unavailable for this game build.");
            return;
        }
        h->SPassExecution_ExecutePass->AddDetour(this, onPass);
        h->ZEntitySceneContext_ClearScene->AddDetour(this, onClear);
        ZMemberDelegate<CameraProbe, void(const SGameUpdateEvent&)> delegate(this, &CameraProbe::update);
        g->GameLoopManager->RegisterFrameUpdate(delegate, 1, EUpdateMode::eUpdatePlayMode);
        registered = true;
        log("Ready. In a loaded mission, press F10 to start or stop the two-camera capture.");
    }
    ~CameraProbe() override {
        if (!registered) return;
        ZMemberDelegate<CameraProbe, void(const SGameUpdateEvent&)> delegate(this, &CameraProbe::update);
        SDK()->Globals()->GameLoopManager->UnregisterFrameUpdate(delegate, 1, EUpdateMode::eUpdatePlayMode);
        SDK()->Hooks()->SPassExecution_ExecutePass->RemoveDetoursWithContext(this);
        SDK()->Hooks()->ZEntitySceneContext_ClearScene->RemoveDetoursWithContext(this);
        clear();
    }
};
}

DEFINE_ZKNT_PLUGIN(CameraProbe)
