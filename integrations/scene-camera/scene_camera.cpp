// SPDX-License-Identifier: GPL-3.0-or-later
#include <IPluginInterface.hpp>
#include <Glacier/ZCamera.hpp>
#include <Glacier/ZRender.hpp>
#include <cstring>
#include <Glacier/ZGameLoopManager.hpp>
#include "owned_output.hpp"
#include "gadget_menu.hpp"
#include "conversation_choices.hpp"
#include "texture_request.hpp"
#include "capture.hpp"
#include "live_preview.hpp"
#include "frame_trace.hpp"
#include "eye_density.hpp"
#include "scene_activity.hpp"
#include "theatre_publisher.hpp"
#include "theatre_idle.hpp"
#include "letterbox_policy.hpp"
#include "arrival_title.hpp"
#include "underwater.hpp"
#include "letterbox_rows.hpp"
#include "foreground_policy.hpp"
#include <Glacier/ZPlayer.hpp>
#include <Glacier/ZScene.hpp>
#include <filesystem>
#include <fstream>
#include <future>
#include <optional>
#include "retail_compatibility.hpp"
#include <atomic>
#include <array>
#include <format>
#include <mutex>
#include <utility>
#include <memory>
#include <map>
#include <wrl/client.h>

namespace {
using flvr::preview::EyeExtent;
using flvr::preview::balanced;

struct Eye {
    ZEntityRef rig{};
    ZEntityRef selector{};
    ZEntityRef following{};
    ZEntityRef monitor{}, material{};
    std::optional<ZObjectRef> originalClients;
    bool geometryHidden{};
    ZEntityRef cameraEntity{};
    ZEntityRef targetEntity{};
    ZCameraEntity* camera{};
};

void log(std::string message) {
    SDK()->Log(spdlog::level::info, "[FirstLightSceneStereo] " + message);
}

class SceneCamera final : public zknt::IPluginInterface {
    std::array<Eye, 2> eyes{};
    std::atomic_bool registered{};
    flvr::theatre::GamePublisher theatre;
    std::atomic_bool theatreReady{};
    bool theatreStarted{},useOpenXR{};
    std::filesystem::path theatreGameFile;
    HANDLE theatreClient{};
    uint64_t nextTheatreCheck{};
    unsigned restartDelayMs{2000};
    flvr::ForegroundHotkey toggleKey,captureKey,timingKey,nightKey;
    std::atomic_bool nightStereo{},automaticNight{};
    flvr::preview::night::Request nightRequest{}; // Present thread only
    std::atomic_bool timingEnabled{};
    HANDLE timingRequest{};
    std::atomic_bool active{};
    std::atomic<uint64_t> updates{};
    flvr::preview::DensitySelection density;
    flvr::preview::FitSelection fit;
    bool fitEnabled{},alignMeter{};
    std::atomic<EyeExtent> renderExtent{balanced};
    std::atomic_bool nativeRequested{}, pairAtRequestedSize{};
    unsigned awaitingSizeUpdates{};
    unsigned starts{};
    bool eyeQueuePrepared{}; // Present thread only
    int inputWidth{},inputHeight{};
    float inputScale{1.0f};
    bool resolutionSaved{};
    bool showHud{true};
    const char* eyeStage{"idle"};
    unsigned generation{1};
    std::atomic<uint64_t> rigForPresent{}, liveGeneration{}, liveRig{}, advancingUpdate{};
    std::mutex liveTransition;
    uint64_t sessionCounter{}, scheduleEpoch{}, lastSchedule{}, observedSchedulePairs{}, scheduleMismatch{}, lastGateStatus{}, globalObserved{};
    bool armed{true};
    std::array<ID3D12Resource*,2> scheduleOwners{};
    int64_t previousGameTime{INT64_MIN};
    std::atomic<uint64_t> presentSerial{},cameraRevision{1};
    uint64_t lastStatus{},lastOffer{},nextReference{},referenceGeneration{};
    std::atomic_bool referenceEnabled{};
    std::mutex projectionLock;
    flvr::preview::PrimaryProjection primary{};
    uint64_t projectionUpdate{},projectionSerial{};
    std::array<ID3D12Resource*,2> loggedOwners{};
    flvr::SceneActivity activity;
    flvr::preview::TheatreIdle menuIdle;
    bool monitorMenus{},parkMenus{};
    std::atomic_bool letterboxEnabled{};
    flvr::retail::ConversationChoices choices;
    bool watchChoices{},choicesShown{},yachtShown{};
    std::uint64_t yachtPrimary{};
    // Present-thread state only. The SDK owns the swapchain and queue.
    std::unique_ptr<flvr::letterbox::Reader> barReader;
    flvr::letterbox::Detector bars;
    uint64_t barsLive{},barsToken{},nextBars{};
    IDXGISwapChain3* barsSwap{};
    ID3D12CommandQueue* barsQueue{};
    unsigned barsWidth{},barsHeight{};
    bool barsShowing{};
    flvr::letterbox::CheckpointOpening checkpointOpening;
    flvr::letterbox::ArrivalTitle arrivalTitle;
    flvr::letterbox::Underwater underwater;
    uint64_t primaryChecks{},primaryBypassed{};
    uint64_t lastMenuProbeLog{};
    flvr::preview::Stream stream;
    void selectLive(uint64_t selected) {
        if(liveRig.load()==selected) return;
        std::lock_guard lock(liveTransition);
        if(liveRig.load()==selected) return;
        const auto epoch=selected?++sessionCounter:0;
        liveGeneration.store(0);
        stream.select(epoch);
        liveRig.store(selected);
        liveGeneration.store(epoch);
    }
    void onSceneEvent(const ZString& event) {
        const std::string_view name=event.c_str();
        activity.notify(name);
        if(name=="GameplayStop" || name=="Paused" || name=="IntroCutStart") selectLive(0);
    }
    void listen(bool add) {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        constexpr uintptr_t names[]{0x2d3f8a8,0x2d3f8b8,0x2d01d60,0x2d01d58,0x2d3f848,0x2cc8970};
        using Listener=ZDelegate<void(const ZString&)>;
        using Subscribe=void(*)(ZGameLoopManager*,const ZString&,const Listener&,int);
        using Unsubscribe=void(*)(ZGameLoopManager*,const ZString&,const Listener&);
        ZMemberDelegate<SceneCamera,void(const ZString&)> callback(this,&SceneCamera::onSceneEvent);
        auto manager=SDK()->Globals()->GameLoopManager;
        for(auto rva:names) {
            const ZString name(std::string_view(reinterpret_cast<const char*>(base+rva)));
            if(add) reinterpret_cast<Subscribe>(base+0x7bfea0)(manager,name,callback,0x11);
            else reinterpret_cast<Unsubscribe>(base+0x7c0100)(manager,name,callback);
        }
    }
    std::mutex captureOwners;
    HANDLE captureEvent{};
    bool captureRequested{};
    unsigned captureAttempts{};
    std::future<std::string> pendingReadback;
    // Non-owning diagnostic tokens only. Accessed under captureOwners.
    std::array<ZRenderTexture2D*,2> loggedColors{};
    std::atomic<uint64_t> appliedOptics{},opticsConfiguredAt{};
    // Protected by captureOwners. Render callbacks can lag the game thread.
    struct CameraSample {
        uint64_t epoch{},profile{},rig{},camera{};
        flvr::preview::HeadSample pose{};
    };
    std::array<CameraSample,16> renderedPoses{};
    void recordPose(const flvr::preview::CameraProfile& p,uint64_t epoch){
        if(p.head.valid()&&epoch)renderedPoses[epoch%renderedPoses.size()]=
            {epoch,p.token,liveGeneration.load(),cameraRevision.load(),p.head};
    }
    static SMatrix43 eyeMatrix(const flvr::preview::CameraProfile& p,unsigned i){
        const auto& r=p.eyeToHead[i].m;SMatrix43 local;
        local.XAxis={r[0][0],r[1][0],r[2][0]};local.YAxis={r[0][1],r[1][1],r[2][1]};
        local.ZAxis={r[0][2],r[1][2],r[2][2]};local.Trans={r[0][3],r[1][3],r[2][3]};
        return local;
    }
    HANDLE control{};
    bool starting{};
    static bool globalsReady() {
        auto* g = SDK()->Globals();
        return g && g->EntitySlotMetadata && *g->EntitySlotMetadata && g->ResourceContainer && *g->ResourceContainer &&
            g->TypeRegistry && *g->TypeRegistry && g->MemoryManager && *g->MemoryManager;
    }
    bool activeOnGameThread{};

    void clear() {
        menuIdle.cancel();
        flvr::offscreen::reset();
        ++generation;
        selectLive(0);
        rigForPresent.store(0);
        active.store(false);
        appliedOptics=0;opticsConfiguredAt=0;awaitingSizeUpdates=0;density.pending.reset();
        activeOnGameThread=false;
        std::array<Eye,2> owned;
        { std::lock_guard lock(captureOwners); owned=std::exchange(eyes,{}); loggedColors={}; pairAtRequestedSize=false; }
        if (!globalsReady()) return;
        for(auto& eye:owned)
            if(eye.rig)SDK()->Functions()->ZEntityManager_DeleteEntity->Call(SDK()->Globals()->EntityManager,eye.rig);
    }

    static STypeID* propertyType(ZEntityRef ref,const char* name) {
        if(!ref || !ref->GetType() || !ref->GetType()->m_pPropertyData)return nullptr;
        const auto id=Hash::Crc32(name,strlen(name));
        for(const auto& item:*ref->GetType()->m_pPropertyData) {
            if(item.m_nPropertyID==id && item.m_pPropertyInfo)return item.m_pPropertyInfo->m_Type;
        }
        return nullptr;
    }
    static bool hasType(ZEntityRef ref,const char* name,const char* expectedId,size_t size) {
        auto* type=propertyType(ref,name);
        auto* meta=type?type->GetTypeInfo():nullptr;
        return meta && meta->pszTypeName && std::string_view(meta->pszTypeName)==expectedId && meta->m_nTypeSize==size;
    }
    static bool setDynamicRoom(ZEntityRef ref, const char* role, int eye) {
        auto* t=propertyType(ref,"m_eRoomBehaviour"); auto* meta=t?t->GetTypeInfo():nullptr;
        if(!meta || !meta->IsEnum() || !meta->pszTypeName || std::string_view(meta->pszTypeName)!="ZSpatialEntity.ERoomBehaviour" ||
           meta->m_nTypeSize!=sizeof(ZSpatialEntity::ERoomBehaviour)) return false;
        auto wanted=ZSpatialEntity::ROOM_DYNAMIC;
        ZObjectRef value;value.Assign(t,&wanted);
        const auto id=Hash::Crc32("m_eRoomBehaviour");
        if(!ref.SetProperty(id,static_cast<const ZObjectRef&>(value))) return false;
        auto after=ref.GetProperty<unsigned>(id);
        if(after.GetTypeID()!=t || !after.GetData() || !meta->m_pTypeFunctions ||
           !meta->m_pTypeFunctions->equal || !meta->m_pTypeFunctions->equal(&wanted,after.GetData())) return false;
        log(std::format("Room membership eye {} {} now ROOM_DYNAMIC",eye,role));return true;
    }
    static bool attachCamera(ZEntityRef source,Eye& eye,int index) {
        const float offset=index?.032f:-.032f;
        if(!hasType(eye.cameraEntity,"m_mTransform","SMatrix43",sizeof(SMatrix43))) {
            log("stop: camera m_mTransform type mismatch");return false;
        }
        log(std::format("eye {} setting reflected spatial parent to main slot {}",index,source.m_EntityIndex));
        if(!bindOne(eye.cameraEntity,"m_eidParent",source) || !bindOne(eye.monitor,"m_eidParent",source))return false;
        SMatrix43 monitorPose;
        // The retained mesh stays invisible while its material requests the final color.
        monitorPose.XAxis=SVector3(1,0,0);
        monitorPose.YAxis=SVector3(0,0,-1);
        monitorPose.ZAxis=SVector3(0,1,0);
        monitorPose.Trans=SVector3(index?.76f:-.76f,0,-2.f);
        if (!eye.monitor.SetProperty("m_mTransform",monitorPose))return false;
        auto actualPose=eye.monitor.GetProperty<SMatrix43>("m_mTransform");
        if(!actualPose.As<SMatrix43>() || std::abs(actualPose.Get().Trans.x-monitorPose.Trans.x)>.0001f)return false;
        if(!eye.monitor.SetProperty("m_bVisible",false))return false;
        SMatrix43 local;
        local.Trans.x=offset;
        log(std::format("eye {} setting local 3x4 transform offset {}",index,offset));
        if(!eye.cameraEntity.SetProperty("m_mTransform",local))return false;
        auto actual=eye.cameraEntity.GetProperty<SMatrix43>("m_mTransform");
        auto* matrix=actual.As<SMatrix43>();
        if(!matrix || std::abs(matrix->Trans.x-offset)>.0001f) {
            log("stop: camera local x offset readback mismatch");return false;
        }
        if(hasType(source,"m_fFovYDeg","float32",sizeof(float)) &&
           hasType(eye.cameraEntity,"m_fFovYDeg","float32",sizeof(float))) {
            log(std::format("eye {} querying reflected active-camera FOV",index));
            auto fov=source.GetProperty<float>("m_fFovYDeg");
            auto* angle=fov.As<float>();
            if(angle && std::isfinite(*angle) && *angle>1.f && *angle<179.f) {
                if(!eye.cameraEntity.SetProperty("m_fFovYDeg",*angle))return false;
                log(std::format("eye {} following native vertical FOV {} degrees",index,*angle));
            }
        }
        eye.following=source;
        return true;
    }

    static bool makeReference(STypeID* type, ZEntityRef ref, ZObjectRef& out) {
        if(!type||!ref)return false;
        const auto* meta=type->GetTypeInfo();
        if(!meta||!meta->pszTypeName||!meta->m_pTypeFunctions)return false;
        const std::string name=meta->pszTypeName;
        if(name=="ZEntityRef" && meta->m_nTypeSize==sizeof(ZEntityRef)) {
            out.Assign(type,&ref);
            return true;
        }
        const bool interfaceRef=name.starts_with("TInterfaceRef<") && name.ends_with(">");
        const bool entityRef=name.starts_with("TEntityRef<") && name.ends_with(">");
        if((!interfaceRef&&!entityRef) || meta->m_nTypeSize!=(interfaceRef?sizeof(TInterfaceRef<void>):sizeof(TEntityRef<void>))){
            log(std::format("Unsupported reflected reference {} size {}",name,meta->m_nTypeSize));return false;
        }
        const auto begin=name.find('<')+1;
        auto argument=name.substr(begin,name.size()-begin-1);
        auto* registry=*SDK()->Globals()->TypeRegistry;
        auto* expected=registry->GetTypeID(ZString::AllocateFromCStr(argument.c_str()));
        void* proven=expected?ref.QueryInterface(expected):nullptr;
        // ICameraEntity publicly inherits IRenderDestinationSource in ZCamera.hpp.
        if(!proven && argument=="IRenderDestinationSource")
            if(auto* camera=ref.QueryInterface<ICameraEntity>())proven=static_cast<IRenderDestinationSource*>(camera);
        if(!proven){log(std::format("Entity {} does not expose required interface {}",ref.m_EntityIndex,argument));return false;}
        if(interfaceRef) {
            TInterfaceRef<void> handle{};
            handle.m_pInterfaceRef=proven;
            handle.m_EntityIndex=ref.m_EntityIndex;
            handle.m_Validation=ref.m_Validation;
            out.Assign(type,&handle);
        }else{
            TEntityRef<void> handle;
            handle.m_entityRef=ref;
            handle.m_pInterfaceRef=proven;
            out.Assign(type,&handle);
        }
        return true;
    }
    static bool bindOne(ZEntityRef destination,const char* prop,ZEntityRef entity) {
        const auto id=Hash::Crc32(prop,strlen(prop));
        log(std::format("reading reflected scalar reference {}",prop));
        if(!propertyType(destination,prop)){log(std::format("missing reference {}",prop));return false;}
        auto previous=destination.GetProperty<unsigned>(id);
        ZObjectRef value;
        if(!makeReference(previous.GetTypeID(),entity,value))return false;
        const bool wrote=destination.SetProperty(id,static_cast<const ZObjectRef&>(value));
        auto after=destination.GetProperty<unsigned>(id);
        const auto* info=value.GetTypeID()->GetTypeInfo();
        bool same=wrote && after.GetTypeID()==value.GetTypeID() && info->m_pTypeFunctions->equal &&
                  info->m_pTypeFunctions->equal(value.GetData(),after.GetData());
        log(std::format("property {} selector/parent slot {} setter {} readbackEqual {}",prop,entity.m_EntityIndex,wrote,same));
        return same;
    }
    static bool authoredReferences(const Eye& eye) {
        auto value=eye.targetEntity.GetProperty<unsigned>("m_aMultiSource");
        auto* type=value.GetTypeID()->GetTypeInfo();
        if(!type || !type->IsArray() || type->m_nTypeSize!=sizeof(TArray<void*>))return false;
        auto& array=reinterpret_cast<const IArrayType*>(type)->containerType;
        auto* element=array.elementType?array.elementType->GetTypeInfo():nullptr;
        if(!element || !element->pszTypeName || std::string_view(element->pszTypeName)!="TEntityRef" ||
           element->m_nTypeSize!=sizeof(TEntityRef<void>) || !array.pVTab || !array.pVTab->getSize ||
           !array.pVTab->begin || array.pVTab->getSize(value.GetData())!=1)return false;
        auto* stored=static_cast<const TEntityRef<void>*>(array.pVTab->begin(value.GetData()));
        if(!stored || stored->m_entityRef.m_pObj!=eye.cameraEntity.m_pObj ||
           stored->m_entityRef.m_Packed!=eye.cameraEntity.m_Packed) {
            log("stop: authored source does not point to this rig's camera");return false;
        }
        auto selected=eye.targetEntity.GetProperty<unsigned>("m_selectedIndex");
        auto* st=selected.GetTypeID()->GetTypeInfo();
        if(!st || !st->pszTypeName || std::string_view(st->pszTypeName)!="TInterfaceRef<IIntValue>" ||
           st->m_nTypeSize!=sizeof(TInterfaceRef<void>))return false;
        auto* index=static_cast<const TInterfaceRef<void>*>(selected.GetData());
        auto* registry=*SDK()->Globals()->TypeRegistry;
        auto* indexId=registry->GetTypeID("IIntValue");
        if(!indexId || !index || index->m_Packed!=eye.selector.m_Packed || !index->m_pInterfaceRef ||
           index->m_pInterfaceRef!=eye.selector.QueryInterface(indexId))return false;
        auto parent=eye.targetEntity.GetProperty<unsigned>("m_eidParent");
        const auto* parentMeta=parent.GetTypeID()->GetTypeInfo();
        if(!parentMeta || !parentMeta->pszTypeName || std::string_view(parentMeta->pszTypeName)!="TEntityRef<ZSpatialEntity>" ||
           parentMeta->m_nTypeSize!=sizeof(TEntityRef<void>))return false;
        auto* linkedParent=static_cast<const TEntityRef<void>*>(parent.GetData());
        if(!linkedParent||linkedParent->m_entityRef.m_pObj!=eye.cameraEntity.m_pObj ||
           linkedParent->m_entityRef.m_Packed!=eye.cameraEntity.m_Packed ||
           linkedParent->m_pInterfaceRef!=eye.cameraEntity.QueryInterface<ZSpatialEntity>())return false;
        log(std::format("actual identities: root {:p}, source-entity {:p}, source-ptr {:p}, destination {:p}, selector-entity {:p}, selector-ptr {:p}",
            static_cast<void*>(eye.rig.m_pObj),static_cast<void*>(eye.cameraEntity.m_pObj),stored->m_pInterfaceRef,
            static_cast<void*>(eye.targetEntity.m_pObj),static_cast<void*>(eye.selector.m_pObj),index->m_pInterfaceRef));
        auto n=eye.selector.GetProperty<int32_t>("m_nValue");
        if(!n.As<int32_t>()||n.Get()!=0)return false;
        auto depth=eye.targetEntity.GetProperty<bool>("m_bStoreDepthOnly");
        if(!depth.As<bool>()||depth.Get())return false;
        log(std::format("authored color destination {} has source camera {} generation {} pointer {:p} and selector {} value zero",
                         eye.targetEntity.m_EntityIndex,stored->m_entityRef.m_EntityIndex,stored->m_entityRef.m_Validation,
                         stored->m_pInterfaceRef,index->m_EntityIndex));
        return true;
    }
    static bool matchesReference(STypeID* tid, const void* data, ZEntityRef expected) {
        if(!tid || !data || !expected) return false;
        auto* t=tid->GetTypeInfo();
        if(!t || !t->pszTypeName) return false;
        const std::string_view name(t->pszTypeName);
        if(name=="ZEntityRef" && t->m_nTypeSize==sizeof(ZEntityRef)) {
            const auto& ref=*static_cast<const ZEntityRef*>(data);return ref.m_pObj==expected.m_pObj && ref.m_Packed==expected.m_Packed;
        }
        if((name=="TEntityRef" || name.starts_with("TEntityRef<")) && t->m_nTypeSize==sizeof(TEntityRef<void>)) {
            const auto& ref=*static_cast<const TEntityRef<void>*>(data); return ref.m_entityRef.m_pObj==expected.m_pObj &&
                ref.m_entityRef.m_Packed==expected.m_Packed && ref.m_pInterfaceRef;
        }
        if(name.starts_with("TInterfaceRef<") && name.ends_with(">") && t->m_nTypeSize==sizeof(TInterfaceRef<void>)) {
            auto sub=std::string(name.substr(14,name.size()-15));
            auto* iface=(*SDK()->Globals()->TypeRegistry)->GetTypeID(ZString::AllocateFromCStr(sub.c_str()));
            const auto& ref=*static_cast<const TInterfaceRef<void>*>(data);
            return iface && ref.m_pInterfaceRef && ref.m_pInterfaceRef==expected.QueryInterface(iface) && ref.m_Packed==expected.m_Packed;
        }
        log(std::format("material reference storage {} size {} is unavailable",name,t->m_nTypeSize));return false;
    }
    static bool checkConsumer(Eye& eye) {
        if(!propertyType(eye.material,"VideoTexture2D_dest")||!propertyType(eye.material,"Clients"))return false;
        auto color=eye.material.GetProperty<unsigned>("VideoTexture2D_dest");
        if(!matchesReference(color.GetTypeID(),color.GetData(),eye.targetEntity))return false;
        auto clients=eye.material.GetProperty<unsigned>("Clients"); auto* meta=clients.GetTypeID()->GetTypeInfo();
        if(!meta || !meta->IsArray() || meta->m_nTypeSize!=sizeof(TArray<void*>))return false;
        auto& container=reinterpret_cast<const IArrayType*>(meta)->containerType;
        if(!container.pVTab||!container.pVTab->getSize||!container.pVTab->begin||container.pVTab->getSize(clients.GetData())!=1 ||
           !matchesReference(container.elementType,container.pVTab->begin(clients.GetData()),eye.monitor))return false;
        eye.originalClients.emplace(static_cast<const ZObjectRef&>(clients));
        constexpr uint32_t originalMaterialSwitch=0xc4708cbfu;
        auto* entityType=eye.material.GetEntity()->GetType();
        if(!entityType || !entityType->m_pPropertyData) return false;
        bool found=false;
        for(const auto& property:*entityType->m_pPropertyData) {
            if(property.m_nPropertyID!=originalMaterialSwitch || !property.m_pPropertyInfo)continue;
            auto* type=property.m_pPropertyInfo->m_Type;
            const auto* meta=type?type->GetTypeInfo():nullptr;
            if(!meta || !meta->pszTypeName || std::string_view(meta->pszTypeName)!="bool" || meta->m_nTypeSize!=sizeof(bool)) return false;
            char display[112]{}; SNamedPropertyInfo named{};
            if(flvr::retail::snapshot(property.GetPropertyInfo(),0,named) && named.m_nPropertyID==originalMaterialSwitch && named.m_pszPropertyName)
                for(size_t i=0;i<sizeof(display)-1;++i) {
                    if(!flvr::retail::snapshot(named.m_pszPropertyName,i,display[i]) || display[i]<' ' || display[i]>'~') {display[i]=0;break;}
                }
            auto before=eye.material.GetProperty<bool>(originalMaterialSwitch);
            if(!before.As<bool>()||!eye.material.SetProperty(originalMaterialSwitch,true))return false;
            auto after=eye.material.GetProperty<bool>(originalMaterialSwitch);
            if(!after.As<bool>() || !after.Get())return false;
            log(std::format("Original material property {:08X} '{}' {} -> {}",originalMaterialSwitch,display,before.Get(),after.Get()));found=true;break;
        }
        if(!found) log("Original material property C4708CBF is absent from runtime material reflection.");
        auto active=eye.material.GetProperty<bool>("Active"),replace=eye.material.GetProperty<bool>("Override");
        if(!active.As<bool>()||!replace.As<bool>()||!active.Get()||!replace.Get())return false;
        log(std::format("Native monitor consumer material {:p} client geometry {:p} texture source {:p} validated",
            static_cast<void*>(eye.material.m_pObj),static_cast<void*>(eye.monitor.m_pObj),static_cast<void*>(eye.targetEntity.m_pObj)));return true;
    }
    static bool screenQuality(Eye& eye,int index) {
        TEntityRef<IRenderDestinationEntity> current{};
        SDK()->Globals()->CameraManagerMain->GetActiveRenderDestinationEntity(current);
        if(!current || !eye.targetEntity) return false;
        const auto source=current.m_entityRef;
        constexpr const char* settings[]={"m_bDrawAtmosphericScattering","m_bDrawWater","m_bDrawTransparent",
            "m_bDrawShadows","m_bDrawCrowds","m_bDrawScatter","m_bDrawGates","m_bDrawDecals","m_bDrawRefractions",
            "m_nGateTraversalDepth"};
        for(const auto name:settings) {
            auto* t=propertyType(source,name);
            if(!t || t!=propertyType(eye.targetEntity,name)) {log(std::format("eye {} screen quality {} has no common reflected type",index,name));continue;}
            const bool numeric=std::string_view(name)=="m_nGateTraversalDepth";
            if(!hasType(source,name,numeric?"int32":"bool",numeric?sizeof(int32_t):sizeof(bool)))return false;
            const auto key=Hash::Crc32(name,strlen(name));
            auto value=source.GetProperty<unsigned>(key),prior=eye.targetEntity.GetProperty<unsigned>(key);
            auto* ops=t->GetTypeInfo()->m_pTypeFunctions;
            if(value.GetTypeID()!=t || prior.GetTypeID()!=t || !value.GetData() || !prior.GetData() || !ops || !ops->equal) return false;
            const auto asInt=[numeric](const ZObjectRef& v){return numeric?*static_cast<const int32_t*>(v.GetData()):int(*static_cast<const bool*>(v.GetData()));};
            const int before=asInt(prior),wanted=asInt(value);
            if(before!=wanted && !eye.targetEntity.SetProperty(key,static_cast<const ZObjectRef&>(value)))return false;
            auto after=eye.targetEntity.GetProperty<unsigned>(key);
            if(after.GetTypeID()!=t || !after.GetData() || !ops->equal(value.GetData(),after.GetData())) return false;
            log(std::format("eye {} active screen quality {} screen={} original={} now={}",index,name,wanted,before,asInt(after)));
        }
        return true;
    }

    static bool setMaterialOnly(Eye& eye,bool hide) {
        if(!eye.material || !eye.monitor || !eye.originalClients) return false;
        const auto key=Hash::Crc32("Clients");
        auto clients=eye.material.GetProperty<unsigned>(key);
        const auto type=clients.GetTypeID();
        if(!type || type!=eye.originalClients->GetTypeID() || !clients.GetData())return false;
        const auto meta=type->GetTypeInfo();
        if(!meta || !meta->IsArray())return false;
        auto& container=reinterpret_cast<const IArrayType*>(meta)->containerType;
        if(!container.pVTab || !container.pVTab->clear || !container.pVTab->getSize) return false;
        if(hide)container.pVTab->clear(clients.GetData());
        const ZObjectRef& requested=hide?static_cast<const ZObjectRef&>(clients):*eye.originalClients;
        if(!eye.material.SetProperty(key,requested))return false;
        auto checked=eye.material.GetProperty<unsigned>(key);
        if(checked.GetTypeID()!=type || !checked.GetData() || container.pVTab->getSize(checked.GetData())!=(hide?0:1)) return false;
        if(!eye.monitor.SetProperty("m_bVisible",!hide))return false;
        auto visible=eye.monitor.GetProperty<bool>("m_bVisible");
        if(!visible.As<bool>() || visible.Get()==hide)return false;
        eye.geometryHidden=hide;
        log(std::format("Owned material {} visible clients {}; physical monitor visible {}",eye.material.m_EntityIndex,
            container.pVTab->getSize(checked.GetData()),visible.Get()));return true;
    }
    bool start(TEntityRef<ZCameraEntity> source) {
        constexpr uint64_t rigId=0x0169f4b4788791dcULL, blueprintId=0x014c8e7506b217b0ULL;
        constexpr std::array<uint64_t,6> ids{0xbef706ac4e24b5aeULL,0x350d6bc5661a3fbfULL,0x349b4a5ca14b8270ULL,0x32d1e8c9c2dca1a4ULL,0xecb063c670ad8c6eULL,0x0aebcfcfa197fae8ULL};
        auto epoch=generation;
        auto* g=SDK()->Globals();
        auto& index=(*g->ResourceContainer)->m_indices;
        const auto rid=ZRuntimeResourceID(rigId),bid=ZRuntimeResourceID(blueprintId);
        if(index.find(rid)==index.end() || index.find(bid)==index.end()){
            log("stop: custom TEMP or TBLU absent from mounted resource registry");return false;
        }
        TResourcePtr<IEntityFactory> factory;
        log("loading only original FirstLightVR monitor rig 0169F4B4788791DC");
        g->ResourceManager->LoadResource(factory,rid);
        if(!factory || factory.GetResourceInfo().rid!=rid || factory.GetResourceInfo().status!=RESOURCE_STATUS_VALID ||
           !source.m_entityRef || epoch!=generation){log("stop: rig load or active scene validation failed");return false;}
        auto* bp=factory.GetResource()->GetBlueprint();
        if(!bp||bp->GetSubEntitiesCount()!=6){log("stop: expected six-node FirstLightVR blueprint");return false;}
        for(int i=0;i<6;++i)if(bp->GetSubEntityIndex(ids[i])!=i){log("stop: custom blueprint identity changed");return false;}
        ++starts;
        const auto [width,height]=density.current;
        for(int i=0;i<2;++i){
            auto& eye=eyes[i];
            log(std::format("instantiating owned {} rig using post-init entity references",i));
            if(!source.m_entityRef || epoch!=generation || !globalsReady()) {log("stop: active scene or source changed before spawning");return false;}
            const uint64_t dynId=0x6e4c000000000000ULL | (uint64_t(GetCurrentProcessId())<<16) | (uint64_t(starts&0x7fffu)<<1) | unsigned(i);
            auto& map=g->EntityManager->m_DynamicEntities;
            if(map.find(dynId)!=map.end()){log("stop: requested scene eye dynamic root ID is occupied");return false;}
            const auto debugName=std::format("FirstLightVR.SceneEye.{}.{}.{}",GetCurrentProcessId(),starts,i);
            TResourcePtr<IEntityFactory> perEyeFactory;
            g->ResourceManager->LoadResource(perEyeFactory,rid);
            if(!perEyeFactory||perEyeFactory.GetResource()!=factory.GetResource()||perEyeFactory.GetResourceInfo().status!=RESOURCE_STATUS_VALID ||
               !source.m_entityRef||epoch!=generation){log("stop: factory or scene changed before explicit creation");return false;}
            SEntityCreateInfo create;
            SDK()->Functions()->SEntityCreateInfo_SEntityCreateInfo->Call(&create,ZString::AllocateFromCStr(debugName.c_str()),perEyeFactory,source.m_entityRef,dynId);
            ZEntityRef newRig{};
            log(std::format("NewEntity eye {} requested id {:016X} factory index {} parent {:p} scene context {:p}",
                i,dynId,perEyeFactory.m_ResourceIndex.val,static_cast<void*>(source.m_entityRef.m_pObj),static_cast<void*>(g->EntityManager->m_pSceneContext)));
            auto* returned=SDK()->Functions()->ZEntityManager_NewEntity->Call(g->EntityManager,newRig,create);
            log(std::format("NewEntity eye {} returned out {} root {:p} slot {} generation {} requested id now registered {}",
                i,returned==&newRig,static_cast<void*>(newRig.m_pObj),newRig.m_EntityIndex,newRig.m_Validation,map.find(dynId)!=map.end()));
            if(i && newRig.m_pObj && newRig.m_pObj==eyes[0].rig.m_pObj){log("stop: engine returned previous root for second explicit ID");return false;}
            if(epoch!=generation || !globalsReady()){
                if(globalsReady()&&newRig)SDK()->Functions()->ZEntityManager_DeleteEntity->Call(g->EntityManager,newRig);
                return false;
            }
            eye.rig=newRig;
            if(!eye.rig){log("stop: custom rig spawning failed");return false;}
            eye.cameraEntity=ZEntityRef(bp->GetSubEntity(eye.rig.m_pObj,1));
            eye.selector=ZEntityRef(bp->GetSubEntity(eye.rig.m_pObj,2));
            eye.targetEntity=ZEntityRef(bp->GetSubEntity(eye.rig.m_pObj,3));
            if(!eye.targetEntity || !flvr::offscreen::bind(i,eye.targetEntity)) {
                log("Owned texture destination type differs. Returning to theatre.");return false;
            }
            eye.monitor=ZEntityRef(bp->GetSubEntity(eye.rig.m_pObj,4));
            eye.material=ZEntityRef(bp->GetSubEntity(eye.rig.m_pObj,5));
            if(!eye.monitor || !eye.material || !checkConsumer(eye)) {log("stop: monitor consumer failed reflected validation");return false;}
            if(!eye.cameraEntity||!eye.targetEntity||!eye.selector){log("stop: authored child missing");return false;}
            if(!setDynamicRoom(eye.cameraEntity,"camera",i) || !setDynamicRoom(eye.targetEntity,"destination",i)) {
                log("stop: dynamic room property failed typed readback");return false;
            }
            if(!screenQuality(eye,i)){log("screen to eye graphics setting readback unavailable");return false;}
            if(!authoredReferences(eye)){log("stop: authored color route failed typed readback");return false;}
            if(!source.m_entityRef||!attachCamera(source.m_entityRef,eye,i)){log("stop: camera attachment failed");return false;}
            if(!setMaterialOnly(eye,true)){log("Could not disable the owned preview mesh. Returning to theatre.");return false;}
            // The previous LDR target requested an sRGB UAV, which D3D12 rejected.
            // Ask the engine for its native linear HDR surface before the render thread allocates it.
            for(const auto& [name, requested]:std::array<std::pair<const char*,bool>,3>{{
                {"m_bNeedsGamma",false},{"m_bUseBGRA",false},{"m_bIsHDR",true}}}) {
                if(!hasType(eye.targetEntity,name,"bool",sizeof(bool))){log(std::format("stop: {} missing native bool",name));return false;}
                const auto id=Hash::Crc32(name,strlen(name)); auto before=eye.targetEntity.GetProperty<bool>(id);
                if(!before.As<bool>() || !eye.targetEntity.SetProperty(id,requested)){log(std::format("stop: {} setter failed",name));return false;}
                auto after=eye.targetEntity.GetProperty<bool>(id);
                if(!after.As<bool>() || after.Get()!=requested){log(std::format("stop: {} readback mismatch",name));return false;}
                log(std::format("eye {} target {} {} to {}",i,name,before.Get(),after.Get()));
            }
            if(!eye.targetEntity.SetProperty("m_nWidth",width)||!eye.targetEntity.SetProperty("m_nHeight",height)){
                log("stop: could not set known destination dimensions");return false;}
            auto x=eye.targetEntity.GetProperty<unsigned>("m_nWidth"),y=eye.targetEntity.GetProperty<unsigned>("m_nHeight");
            if(!x.As<unsigned>() || !y.As<unsigned>() || x.Get()!=width||y.Get()!=height){
                log("stop: destination dimension readback failed");return false;}
            log(std::format("eye {} bound same-rig camera {} to destination {} {}x{}",i,eye.cameraEntity.m_EntityIndex,eye.targetEntity.m_EntityIndex,width,height));
        }
        if(eyes[0].rig.m_pObj==eyes[1].rig.m_pObj || eyes[0].cameraEntity.m_pObj==eyes[1].cameraEntity.m_pObj ||
           eyes[0].targetEntity.m_pObj==eyes[1].targetEntity.m_pObj || eyes[0].selector.m_pObj==eyes[1].selector.m_pObj) {
            log("stop: actual left/right root, camera, destination or selector pointers alias");return false;
        }
        activeOnGameThread=true;
        rigForPresent.store(generation);
        active.store(true);
        log("Both scene camera sources and texture destinations are ready.");
        return true;
    }

    void logOwners(const std::array<flvr::retail::OwnedOutput,2>& owners) {
        // Present has already validated the pair. Do not poll the same entities
        // again on the simulation thread solely to report wrapper changes.
        for(unsigned i=0;i<owners.size();++i){
            const auto& o=owners[i];
            if(o.color!=loggedColors[i]){
                loggedColors[i]=o.color;
                log(std::format("Final destination owner eye {} graph {:p} -> destination {:p} -> ZRenderTexture2D {:p} -> ID3D12Resource {:p} format {} size {}x{}",
                    i,static_cast<void*>(o.graph),o.destination,static_cast<void*>(o.color),static_cast<void*>(o.resource),
                    unsigned(o.desc.eFormat),o.desc.nWidth,o.desc.nHeight));
            }
        }
    }

    void rebuildAt(EyeExtent wanted) {
        clear();
        density.apply(wanted);
        renderExtent.store(wanted);
        log(std::format("Next owned stereo rig will render {}x{} per eye.",wanted.width,wanted.height));
    }
    void fallbackDensity() {
        const auto failed=density.current;
        if(auto full=fit.recover()){
            log(std::format("Optical fit {}x{} unavailable. Restoring full {}x{} sources.",failed.width,failed.height,full->width,full->height));
            rebuildAt(*full);return;
        }
        density.reject();
        rebuildAt(balanced);
        log(std::format("The requested {}x{} pair was unavailable. Rebuilding at {}x{}.",failed.width,failed.height,balanced.width,balanced.height));
    }

    bool configureOptics(){
        flvr::preview::CameraProfile p;
        const auto size=density.current;
        flvr::preview::OpticalExtent plan{};
        if(!stream.camera_profile(float(size.width)/size.height,p,0.f,&plan,alignMeter&&density.native))return true;
        if(!plan.standard.pixels())return false;
        const auto wanted=fitEnabled&&density.native?fit.choose(plan):plan.standard;
        if(auto change=density.next(wanted,GetTickCount64())){
            if(fitEnabled&&density.native){
                fit.applying(*change,plan);
                log(std::format("Optical fit full {}x{}, selected {}x{}, common guard 8 px on trimmed edges.",
                                plan.standard.width,plan.standard.height,change->width,change->height));
            }
            log(std::format("Headset source recommendation {}x{}, local memory allowance {} pixels per eye; rebuilding at {}x{}.",
                p.recommendedSourceWidth,p.recommendedSourceHeight,p.availableEyePixels,change->width,change->height));
            rebuildAt(*change);
            return true;
        }
        // Keep the theatre up during the initial density negotiation.
        const auto activeProfile=appliedOptics.load();
        if(density.pending && !activeProfile)return true;
        if(activeProfile && activeProfile==p.token){
            // A parent transform can move the view into a different room
            // without refreshing what these offscreen cameras can see.
            // Reapply the fixed projection to both owned cameras in the
            // same game update. This leaves the main camera untouched.
            // Build one owned SDK value for these two synchronous callbacks.
            // Both cameras still receive their own change notification.
            constexpr auto aspectId=Hash::Crc32("m_fAspectWByH");
            static_assert(aspectId==0x5ca15aabu);
            const ZVariant<float> aspect(p.sourceAspect);
            std::lock_guard guard(captureOwners);
            for(unsigned i=0;i<2;++i){
                auto& camera=eyes[i].cameraEntity;
                if(p.head.valid()){
                    auto pose=eyeMatrix(p,i);
                    if(!camera.SetProperty("m_mTransform",pose))return false;
                }
                if(!camera.SetProperty(aspectId,static_cast<const ZObjectRef&>(aspect)))return false;
            }
            uint64_t epoch{};
            if(useOpenXR&&flvr::retail::snapshot(GetModuleHandleW(nullptr),0x5fbea48,epoch))
                recordPose(p,epoch);
            return true;
        }
        std::lock_guard guard(captureOwners);appliedOptics=0;
        for(unsigned i=0;i<2;++i){
            auto eye=eyes[i].cameraEntity;
            if(!hasType(eye,"m_mTransform","SMatrix43",sizeof(SMatrix43))||
               !hasType(eye,"m_fFovYDeg","float32",sizeof(float))||
               !hasType(eye,"m_fAspectWByH","float32",sizeof(float))||
               !hasType(eye,"m_bAutoAspect","bool",sizeof(bool)))return false;
            // Our camera template has a fixed 3:2 frustum. The game keeps
            // that value even after the render target changes to 15:11.
            auto automatic=eye.GetProperty<bool>("m_bAutoAspect");
            if(!automatic.As<bool>()||automatic.Get()||!eye.SetProperty("m_fAspectWByH",p.sourceAspect))return false;
            auto local=eyeMatrix(p,i);
            if(!eye.SetProperty("m_mTransform",local)||!eye.SetProperty("m_fFovYDeg",p.verticalFovDegrees))return false;
            auto storedTransform=eye.GetProperty<SMatrix43>("m_mTransform");auto storedFov=eye.GetProperty<float>("m_fFovYDeg");
            auto* actual=storedTransform.As<SMatrix43>();auto* fov=storedFov.As<float>();
            const auto same=[](const SVector3& a,const SVector3& b){return (a-b).Length()<.0001f;};
            auto storedAspect=eye.GetProperty<float>("m_fAspectWByH");
            auto storedAuto=eye.GetProperty<bool>("m_bAutoAspect");
            if(!actual||!fov||!storedAspect.As<float>()||!storedAuto.As<bool>()||
               !flvr::preview::matches_projection(p,*fov,storedAspect.Get(),storedAuto.Get())||
               !same(local.XAxis,actual->XAxis)||!same(local.YAxis,actual->YAxis)||!same(local.ZAxis,actual->ZAxis)||!same(local.Trans,actual->Trans))return false;
        }
        uint64_t nativeEpoch{};if(!flvr::retail::snapshot(GetModuleHandleW(nullptr),0x5fbea48,nativeEpoch)||!nativeEpoch)return true;
        opticsConfiguredAt=nativeEpoch;appliedOptics=p.token;
        recordPose(p,nativeEpoch);
        log(std::format("Verified two headset camera transforms and VFOV {} for profile {}, source {}x{}, recommended density {}x{}, renderer epoch {}, IPD x {} mm",
            p.verticalFovDegrees,p.token,size.width,size.height,p.recommendedSourceWidth,p.recommendedSourceHeight,nativeEpoch,
            1000.f*(p.eyeToHead[1].m[0][3]-p.eyeToHead[0].m[0][3])));
        log(std::format("Verified both fixed eye projections at aspect {} for a {}x{} raster.",p.sourceAspect,size.width,size.height));
        return true;
    }

    // Game-thread observations only. Never call COM methods on game-owned
    // render resources here. They are identity tokens, just as in logOwners.
    flvr::preview::MenuSample readMenuSample() {
        flvr::preview::MenuSample s{};
        const auto screen=theatre.receipt();
        if(!screen.serial)return {};
        s.request=screen.request;s.output=screen.version;s.shown=screen.serial;
        s.present=presentSerial.load();
        s.rig=rigForPresent.load();
        const auto game=GetModuleHandleW(nullptr);
        if(!s.rig || liveGeneration.load() || !flvr::retail::snapshot(game,0x5fbea48,s.renderer))return {};
        std::array<flvr::retail::OwnedOutput,2> outputs{};
        for(unsigned i=0;i!=2;++i){
            auto& o=outputs[i];
            flvr::retail::SchedulerSelection selected{};
            if(!flvr::retail::observe_owner(eyes[i].targetEntity,o) ||
               o.desc.nWidth!=density.current.width || o.desc.nHeight!=density.current.height ||
               !flvr::retail::observe_selection(o,selected)||!selected.active||selected.hidden||!selected.surfaceKind||
               !selectedCamera(eyes[i],selected.sourceHandle)||
               !flvr::retail::snapshot(o.destination,0x130,s.rendered[i]))return {};
            s.owners[i]=reinterpret_cast<uintptr_t>(o.resource);
        }
        uint64_t after{};
        if(outputs[0].graph==outputs[1].graph||outputs[0].destination==outputs[1].destination||
           outputs[0].color==outputs[1].color||!flvr::retail::snapshot(game,0x5fbea48,after)||
           after!=s.renderer||s.rig!=rigForPresent.load()||liveGeneration.load())return {};
        return s;
    }
    void observeMenu(bool playing,bool character,bool loadout,uint64_t now) {
        using flvr::preview::MenuKind;
        const auto kind=loadout?MenuKind::loadout:activity.paused_only()?MenuKind::pause:MenuKind::none;
        if(!playing||!character||!activeOnGameThread||!pairAtRequestedSize.load()||
           !theatreReady.load()||liveGeneration.load()){
            menuIdle.cancel();return;
        }
        const char* name=loadout?"loadout":"pause";
        const auto proof=menuIdle.update(kind,now,[&]{
            const auto sample=readMenuSample();
            // Missing samples and frozen epochs are useful outcomes as well.
            // Keep these separate from records of successful stereo submission.
            if(now-lastMenuProbeLog>=2000){
                lastMenuProbeLog=now;
                log(std::format("Menu camera sample {} rig={} shown={} present={} renderer={} eyes={}/{} eligible={}",
                    name,sample.rig,sample.shown,sample.present,sample.renderer,
                    sample.rendered[0],sample.rendered[1],sample.valid()));
            }
            return sample;
        });
        if(!proof)return;
        log(std::format("Menu {} verified {} samples over {} ms, OFFSCREEN {}..{}, displayed primary {}..{}.",
            name,proof->samples,proof->elapsedMs,proof->firstEpoch,proof->lastEpoch,proof->firstShown,proof->lastShown));
        if(!parkMenus||!activeOnGameThread||liveGeneration.load()||!globalsReady())return;
        // Keep the rig intact if a tool selected one of its cameras or the
        // game switched to a different parent while opening the menu.
        TEntityRef<ZCameraEntity> camera{};
        SDK()->Functions()->ZCameraManagerMain_GetActiveMainCamera->Call(SDK()->Globals()->CameraManagerMain,camera);
        if(!camera)return;
        for(const auto& eye:eyes){
            if(!eye.rig||!eye.following||camera.m_entityRef.m_pObj==eye.cameraEntity.m_pObj||
               camera.m_entityRef.m_pObj!=eye.following.m_pObj||
               camera.m_entityRef.m_Packed!=eye.following.m_Packed)return;
        }
        const bool stillEligible=loadout?activity.gameplay(true,true,true):activity.paused_only();
        if(!stillEligible)return;
        log(std::format("Releasing both hidden scene cameras for {}. The theatre stays active.",name));
        clear();
    }

    void update(const SGameUpdateEvent& e) {
        superviseTheatre();
        updates.fetch_add(1);
        const auto time=static_cast<int64_t>(e.m_GameTimeCurrent);
        const bool advancing=static_cast<int64_t>(e.m_GameTimeDelta)>0;
        if(advancing && time!=previousGameTime) {previousGameTime=time;advancingUpdate.fetch_add(1);}
        auto* g=SDK()->Globals();
        const auto* context=g && g->EntityManager?static_cast<ZEntitySceneContext*>(g->EntityManager->m_pSceneContext):nullptr;
        const auto* data=g?g->LocalPlayerData:nullptr;
        const bool playing=context && context->m_LoadingStage==ESceneLoadingStage::eLoading_ScenePlaying;
        const bool character=playing && data && g->EntitySlotMetadata && *g->EntitySlotMetadata && data->m_pCharacterImpl && data->m_pCharacterImpl->m_pCharacter;
        // Scene events can remain latched across a game transition. The
        // Retail scene, player character and advancing game clock are the
        // authoritative indicators that gameplay has resumed.
        const bool running=playing&&character&&advancing;
        const bool loadout=running && flvr::retail::gadget_menu_open(
                reinterpret_cast<const std::byte*>(GetModuleHandleW(nullptr))+flvr::retail::menuManagerRva,
                *g->EntitySlotMetadata,
                [](const void* object,std::size_t offset,auto& out){return flvr::retail::snapshot(object,offset,out);});
        const bool gameplay=running&&!loadout;
        if(gameplay&&monitorMenus)menuIdle.cancel();
        selectLive(gameplay?rigForPresent.load():0);
        if(useOpenXR&&letterboxEnabled.load())choices.update(gameplay?liveGeneration.load():0,GetTickCount64());
        if(starting) return;
        DWORD foregroundProcess{};
        GetWindowThreadProcessId(GetForegroundWindow(),&foregroundProcess);
        const bool focused=foregroundProcess==GetCurrentProcessId();
        const auto down=[](int key){return (GetAsyncKeyState(key)&0x8000)!=0;};
        const bool modifiers=focused&&down(VK_CONTROL)&&down(VK_SHIFT);
        const bool toggle=toggleKey.poll(focused,[&]{return down(VK_F9);}) ||
                          (control&&WaitForSingleObject(control,0)==WAIT_OBJECT_0);
        if(captureKey.poll(focused,[&]{return modifiers&&down(VK_F7);})&&captureEvent)SetEvent(captureEvent);
        if(useOpenXR&&nightKey.poll(focused,[&]{return modifiers&&down(VK_F5);})){
            const bool dim=!nightStereo.load();
            automaticNight.store(false); // Explicit hotkey control until restart.
            nightStereo.store(dim);
            log(dim?"OpenXR stereo exposure offset -2.25 EV.":"OpenXR stereo exposure offset 0 EV.");
        }
        if(timingEnabled.load()){
            const bool chord=timingKey.poll(focused,[&]{return modifiers&&down(VK_F6);});
            const bool request=timingRequest&&WaitForSingleObject(timingRequest,0)==WAIT_OBJECT_0;
            if((request||chord)&&stream.begin_timing())
                log("Recording 30 seconds of stereo pacing in %LOCALAPPDATA%/FirstLightVR/timings.");
        }
        if(toggle) {
            armed=!armed;
            log(armed?"Live stereo armed; waiting for an advancing player camera.":"Live stereo disarmed.");
        }
        if(!armed) {if(activeOnGameThread)clear();return;}
        if(!globalsReady()) {if(activeOnGameThread)clear();return;}
        if(!gameplay) {
            const auto now=GetTickCount64();
            if(monitorMenus)observeMenu(playing,character,loadout,now);
            if(now-lastGateStatus>=2000) {lastGateStatus=now;log(std::format(
                "Theatre gate scene={} character={} delta={} playingAfterEvents={} stage={}",
                playing,character,static_cast<int64_t>(e.m_GameTimeDelta),activity.gameplay(true,true,true),
                context?static_cast<int>(context->m_LoadingStage):-1));}
            return;
        }
        TEntityRef<ZCameraEntity> mainCamera{};
        SDK()->Functions()->ZCameraManagerMain_GetActiveMainCamera->Call(SDK()->Globals()->CameraManagerMain, mainCamera);
        if (!mainCamera) {
            if (activeOnGameThread) clear();
            log("No current game camera.");
            return;
        }
        density.set_mode(nativeRequested.load());
        if(!density.native)fit.reset();
        if(!density.native && density.current!=balanced) {rebuildAt(balanced);return;}
        if(activeOnGameThread && density.current!=balanced &&
           ((!pairAtRequestedSize && ++awaitingSizeUpdates>=480) || stream.failed(liveGeneration.load()))) {
            fallbackDensity();return;
        }
        if (!activeOnGameThread) {
            starting=true;
            const bool ok=start(mainCamera);
            starting=false;
            if (!ok) {
                if(density.current!=balanced){fallbackDensity();return;}
                armed=false;clear();
                log("Camera, destination, size setter or source binding was unavailable.");
            }
            return;
        }
        for(const auto& eye:eyes) if(mainCamera.m_entityRef.m_pObj==eye.cameraEntity.m_pObj) return;
        if(activeOnGameThread && mainCamera.m_entityRef.m_pObj!=eyes[0].following.m_pObj) {
            const auto eventName=std::format(L"Local\\FirstLightVR.CalibrationActive.{}",GetCurrentProcessId());
            if(HANDLE event=OpenEventW(SYNCHRONIZE,FALSE,eventName.c_str())) {
                const bool calibrating=WaitForSingleObject(event,0)==WAIT_OBJECT_0;CloseHandle(event);
                if(calibrating) return;
            }
        }
        if(mainCamera.m_entityRef.m_Packed!=eyes[0].following.m_Packed ||
           mainCamera.m_entityRef.m_pObj!=eyes[0].following.m_pObj)++cameraRevision;
        for (int i = 0; i < 2; ++i) {
            if (!eyes[i].cameraEntity || !eyes[i].targetEntity) {
                clear();
                return;
            }
            if(mainCamera.m_entityRef.m_Packed!=eyes[i].following.m_Packed || mainCamera.m_entityRef.m_pObj!=eyes[i].following.m_pObj){
                appliedOptics=0;
                if(!attachCamera(mainCamera.m_entityRef,eyes[i],i)){clear();return;}
            }
        }
        if(!configureOptics()){
            if(fit.fullSize){fallbackDensity();return;}
            log("Owned camera projection readback failed; returning to theatre.");armed=false;clear();
        }
    }

    static bool selectedCamera(const Eye& eye,uint32_t handle) {
        if(!eye.cameraEntity || handle==UINT32_MAX)return false;
        auto camera=eye.cameraEntity.QueryInterface<ZRenderableEntity>();
        auto graph=camera?camera->m_pRenderGraphData:nullptr;
        if(!graph || graph->m_pRenderableEntity!=camera || graph->m_nType!=6) return false;
        void* pool{};
        uint32_t graphIndex{},verifiedGeneration{},denseIndex{};
        const auto position=(handle & 0xfffff)*sizeof(uint32_t);
        return flvr::retail::snapshot(GetModuleHandleW(nullptr),0x5fa5fe0,pool) && pool &&
            flvr::retail::snapshot(graph,0x20,graphIndex) &&
            flvr::retail::snapshot(pool,0x78+position,verifiedGeneration) && verifiedGeneration==(handle>>20) &&
            flvr::retail::snapshot(pool,0x400078+position,denseIndex) && denseIndex==graphIndex;
    }
    static HookResult<void> onConfigured(void* context,
        Hook<void(ZTemplateEntityFactory*,ZEntityType**,void*,void*,void*)>*,
        ZTemplateEntityFactory* factory,ZEntityType** root,void*,void*,void*) {
        static_cast<SceneCamera*>(context)->choices.collect(factory,root);
        return HookAction::Continue{};
    }
    static HookResult<void> onClear(void* context, Hook<void(ZEntitySceneContext*, bool)>*, ZEntitySceneContext*, bool) {
        auto* self=static_cast<SceneCamera*>(context);
        self->choices.reset();
        self->clear();
        return HookAction::Continue{};
    }

public:
    void OnDrawMenu(zknt::IImGuiRenderer*) override {
        if(!registered) return;
        if(ImGui::Button("VR eye resolution")) ImGui::OpenPopup("FirstLightVR density");
        if(!ImGui::BeginPopup("FirstLightVR density")) return;
        if(useOpenXR){
            ImGui::TextUnformatted("OpenXR  /  per eye");
            if(ImGui::Checkbox("Show gameplay HUD (experimental)",&showHud)){
                stream.show_hud(showHud);
                SetSettingBool("rendering","show_hud",showHud);
            }
            ImGui::Separator();
            for(const auto preset:std::array<EyeExtent,5>{{{0,0},{1920,1920},{2560,2560},{3200,3200},{3840,3552}}}){
                const auto label=preset.width?std::format("{} x {}",preset.width,preset.height):std::string("Headset default");
                if(ImGui::Selectable(label.c_str(),inputWidth==int(preset.width)&&inputHeight==int(preset.height),
                                     ImGuiSelectableFlags_DontClosePopups)){
                    inputWidth=int(preset.width);inputHeight=int(preset.height);resolutionSaved=false;
                }
            }
            ImGui::SetNextItemWidth(180);
            if(ImGui::InputInt("Width",&inputWidth,64,256))resolutionSaved=false;
            ImGui::SetNextItemWidth(180);
            if(ImGui::InputInt("Height",&inputHeight,64,256))resolutionSaved=false;
            ImGui::SetNextItemWidth(180);
            if(ImGui::SliderFloat("Scale",&inputScale,.25f,1.5f,"%.2fx",ImGuiSliderFlags_AlwaysClamp))resolutionSaved=false;
            const bool automatic=!inputWidth&&!inputHeight;
            const auto settings=flvr::preview::RenderResolution::settings(inputWidth,inputHeight,inputScale);
            if(!automatic&&!settings.base.width)ImGui::TextUnformatted("Use 640-16384 for both sides or 0 x 0 for Auto.");
            else {
                if(!automatic){
                    const auto result=settings.target(settings.base,{16384,16384});
                    ImGui::Text("Requested per eye: %u x %u",result.width,result.height);
                }
                if(ImGui::Button("Save for next launch")){
                    SetSettingInt("rendering","render_width",inputWidth);
                    SetSettingInt("rendering","render_height",inputHeight);
                    SetSettingDouble("rendering","render_scale",settings.scale);
                    SetSettingBool("rendering","headset_density",true);
                    resolutionSaved=true;
                }
                if(resolutionSaved)ImGui::TextUnformatted("Saved. Restart the game to apply.");
            }
            ImGui::EndPopup();
            return;
        }
        for(bool native:{false,true}) {
            const bool selected=nativeRequested.load()==native;
            if(ImGui::MenuItem(native?"Headset recommendation":"Balanced (960 x 704)",nullptr,selected) && !selected) {
                SetSettingBool("rendering","headset_density",native);
                nativeRequested.store(native);
            }
        }
        ImGui::EndPopup();
    }
    static HookResult<void> projectionCallback(void* context,Hook<void(const SRenderCameraData&,uint32_t)>*,
                                                const SRenderCameraData& c,uint32_t index){
        auto& self=*static_cast<SceneCamera*>(context);
        const auto rig=self.liveGeneration.load();
        if(!rig||!self.referenceEnabled.load()||index!=1)return HookAction::Continue{};
        const auto serial=self.presentSerial.load()+1,source=self.cameraRevision.load(),update=self.advancingUpdate.load();
        uint64_t native{};
        std::array<float,16> clip{};
        std::memcpy(clip.data(),&c.m_CameraViewToClip,sizeof(clip));
        if(!flvr::retail::snapshot(GetModuleHandleW(nullptr),0x5fbea48,native))return HookAction::Continue{};
        auto view=flvr::preview::PrimaryProjection::decode(clip,rig,native,serial,source,GetTickCount64());
        std::unique_lock guard(self.projectionLock,std::try_to_lock);
        if(guard&&serial==self.presentSerial.load()+1&&rig==self.liveGeneration.load()&&
           source==self.cameraRevision.load()&&update==self.advancingUpdate.load()){
            // Multiple main-view callbacks within one interval are ambiguous.
            if(serial==self.projectionSerial)view={};
            self.projectionSerial=serial;self.primary=view;self.projectionUpdate=update;
        }
        return HookAction::Continue{};
    }
    flvr::preview::ReferenceFrame referenceFor(void* host,uint64_t live,uint64_t serial,uint64_t native,
                                                uint64_t global,uint64_t update,uint64_t now) noexcept {
        flvr::preview::ReferenceFrame frame{};
        if(useOpenXR){
            frame.nightStereo=nightStereo.load();
            frame.camera=cameraRevision.load();
            // Use the latest paired camera write at or before this image.
            // Never substitute a future pose from a later game update.
            for(uint64_t lag=0;lag<renderedPoses.size()&&lag<native;++lag){
                const auto& entry=renderedPoses[(native-lag)%renderedPoses.size()];
                if(entry.epoch==native-lag&&entry.profile==appliedOptics.load()&&
                   entry.rig==live&&entry.camera==frame.camera){
                    frame.head=entry.pose;break;
                }
            }
            if(letterboxEnabled.load()&&barsSwap&&barsLive==live&&!barsShowing){
                frame.fullPrimarySerial=bars.full_frame(now);
                if(!frame.nightStereo&&automaticNight.load()&&nightRequest.surface==barsToken){
                    frame.nightRequest=nightRequest;
                    if(nightRequest.primary.serial!=frame.fullPrimarySerial)frame.nightRequest.primary={};
                }
            }
            return frame;
        }
        if(!referenceEnabled.load())return frame;
        frame.enabled=true;frame.camera=cameraRevision.load();
        if(referenceGeneration==live&&now<nextReference)return frame;
        referenceGeneration=live;nextReference=now+125;frame.requested=true;
        if(native!=global)return frame;
        {
            std::unique_lock guard(projectionLock,std::try_to_lock);
            if(!guard||projectionUpdate!=update||!primary.matches(live,native,serial,frame.camera,now))return frame;
            frame.view=primary;
        }
        uint64_t check{};
        try{
            if(!theatre.reference(host,frame)||liveGeneration.load()!=live||cameraRevision.load()!=frame.camera||
               advancingUpdate.load()!=update||presentSerial.load()!=serial||
               !flvr::retail::snapshot(GetModuleHandleW(nullptr),0x5fbea48,check)||check!=native)frame.swap=nullptr;
        }catch(...){frame.swap=nullptr;}
        return frame;
    }
    void observeLetterbox(zknt::IDirectXTKRenderer* host,uint64_t live,uint64_t serial,uint64_t now) {
        if(!letterboxEnabled.load())return;
        if(live!=barsLive) {
            barsLive=live;barsShowing=choicesShown=yachtShown=false;nextBars=0;
            barsSwap=nullptr;barsQueue=nullptr;
            bars.advance(++barsToken,now);
        }
        if(!live)return;
        try {
            if(!barReader)barReader=std::make_unique<flvr::letterbox::Reader>();
            bars.advance(barsToken,now);
            const auto profile=useOpenXR?appliedOptics.load():0;
            if(barsSwap && bars.changedOptics(profile)) {
                bars.advance(++barsToken,now,true,profile);
                nextBars=0;
            }
            const unsigned nightScene=useOpenXR&&automaticNight.load()&&!nightStereo.load()
                ?(choices.malta_intro(live)?1u:choices.pepper_drive(live)?2u:choices.malta_play(live)?3u:0u):0u;
            if(nightRequest.scene!=nightScene||nightRequest.surface!=barsToken)nightRequest={};
            nightRequest.scene=nightScene;
            nightRequest.sample=0;
            if(now>=nextBars) {
                nextBars=now+150;
                flvr::preview::ReferenceFrame source{};
                const bool readable=theatre.reference(host,source);
                if(readable && flvr::letterbox::supported(source.width,source.height)) {
                    if(source.swap!=barsSwap || source.queue!=barsQueue ||
                       source.width!=barsWidth || source.height!=barsHeight) {
                        bars.advance(++barsToken,now,useOpenXR,profile);
                        barsSwap=source.swap;barsQueue=source.queue;
                        barsWidth=source.width;barsHeight=source.height;
                    }
                    if(barReader->submit(source.swap,source.queue,serial,barsToken,now,useOpenXR)&&nightScene)
                        nightRequest.sample=serial;
                } else if(readable || !useOpenXR) {
                    if(barsSwap)bars.advance(++barsToken,now);
                    barsSwap=nullptr;barsQueue=nullptr;
                }
                // A missing OpenXR sample ages out normally. Keep the last
                // verified identity so its return cannot restart a spent hold.
            }
            if(useOpenXR&&barsSwap&&bars.awaitingFull()) {
                if(choices.ice_finale(live)&&bars.expectFilm())
                    log(std::format("Ice finale startup protected at primary Present {} (generation {}).",serial,live));
                else if(choices.titled_intro(live)&&checkpointOpening.arm(bars,live,flvr::letterbox::Intro::titled))
                    log(std::format("Chapter title startup protected at primary Present {} (generation {}).",serial,live));
                else if(choices.office_intro(live)&&checkpointOpening.arm(bars,live,flvr::letterbox::Intro::office))
                    log(std::format("Office intro startup protected at primary Present {} (generation {}).",serial,live));
                else if(choices.malta_intro(live)&&bars.expectFilm(flvr::letterbox::Intro::malta))
                    log(std::format("Malta intro startup protected at primary Present {} (generation {}).",serial,live));
            }
            if(nightRequest.surface!=barsToken)nightRequest.primary={};
            nightRequest.surface=barsToken;
            const bool arrival=useOpenXR&&barsSwap&&choices.basic_arrival(live);
            const bool water=useOpenXR&&barsSwap&&choices.clover_water(live);
            const bool wasUnderwater=underwater.active();
            underwater.advance(live,barsToken,now,water);
            const bool wasArrival=arrivalTitle.active();
            arrivalTitle.advance(live,barsToken,now,arrival);
            while(auto sample=barReader->poll(nightScene!=0)) {
                if(sample->width!=barsWidth||sample->height!=barsHeight)continue;
                const bool wasRound=bars.round_view_active();
                const bool hadChoices=bars.choices_active();
                const bool hadTitle=bars.title_visible();
                bars.observe(sample->generation,sample->serial,sample->ms,now,
                             sample->width,sample->height,sample->brightness,
                             sample->aperture?&*sample->aperture:nullptr,sample->choices,sample->title,
                             useOpenXR&&checkpointOpening.canWatchTitle(live)&&choices.titled_intro(live));
                if(water&&sample->aperture)
                    underwater.observe(sample->generation,sample->serial,sample->ms,now,*sample->aperture);
                if(arrival)
                    arrivalTitle.observe(sample->generation,sample->serial,sample->ms,now,
                                         sample->aperture.has_value(),sample->serial==bars.full_frame(now),sample->title);
                if(nightScene&&sample->generation==barsToken&&sample->serial==bars.full_frame(now))
                    nightRequest.primary={sample->serial,sample->ms,sample->exposure};
                if(!hadTitle&&bars.title_visible())
                    log(std::format("Chapter title on original screen at Present {} (generation {}).",sample->serial,live));
                if(!hadChoices&&bars.choices_active())
                    log(std::format("Dialogue keycaps confirmed at Present {} (generation {}).",sample->serial,live));
                if(!wasRound&&bars.round_view_active())
                    log(std::format("Round primary view detected at Present {} (generation {}).",sample->serial,live));
            }
            if(bars.finishIntroSample(now))
                log(std::format("Intro startup expired without recent grid at primary Present {} (generation {}).",serial,live));
            if(useOpenXR)checkpointOpening.observeTitle(bars,live);
            const bool havePrimary=useOpenXR&&barsSwap&&bars.recent_primary(now);
            const bool prompt=havePrimary&&choices.active(live);
            const bool yacht=useOpenXR&&barsSwap&&flvr::letterbox::yacht_hold(
                choices.yacht_active(live),havePrimary,yachtPrimary==barsToken,yachtShown);
            if(yacht)yachtPrimary=barsToken;
            if(yacht!=yachtShown){
                yachtShown=yacht;
                log(std::format("Yacht dialogue {} at Present {} (generation {}).",
                    yacht?"entered":"released",serial,live));
            }
            if(prompt!=choicesShown){
                choicesShown=prompt;
                log(std::format("Conversation responses {} at Present {} (generation {}).",
                    prompt?"visible":"hidden",serial,live));
            }
            if(wasArrival!=arrivalTitle.active())
                log(std::format("Basic training title {} at primary Present {} (generation {}).",
                    arrivalTitle.active()?"entered":"released",serial,live));
            if(wasUnderwater!=underwater.active())
                log(std::format("Clover underwater close-up {} at primary Present {} (generation {}).",
                    underwater.active()?"entered":"released",serial,live));
            const bool desired=yacht||prompt||arrivalTitle.active()||underwater.active()||bars.active()||(useOpenXR?bars.awaitingFull():bars.startingWide(now));
            if(barsShowing!=desired&&stream.letterbox_theatre(live,serial,desired)) {
                barsShowing=desired;
                log(std::format("Letterbox theatre {} at primary Present {} ({}x{}, generation {}).",
                    barsShowing?"entered":"released",serial,barsWidth,barsHeight,live));
            }
            if(useOpenXR&&!desired&&!barsShowing)checkpointOpening.observeRelease(bars,live,now);
        }catch(const std::exception& error) {
            letterboxEnabled=false;
            if(barsShowing)stream.letterbox_theatre(live,serial,false);
            log(std::format("Letterbox detection stopped. Normal stereo selection continues. {}",error.what()));
        }
    }

    void OnDraw2D(zknt::IDirectXTKRenderer* host) override {
        const auto drawBeginNs=timingEnabled.load()?flvr::timing::now_ns():0;
        // ZKntSDK invokes this from DirectXTKRenderer::Draw on the DXGI Present thread.
        if(pendingReadback.valid()) {
            if(pendingReadback.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
                try { log(pendingReadback.get()); } catch (const std::exception& e) { log(e.what()); }
            }
        }
        if(!pendingReadback.valid() && captureEvent && WaitForSingleObject(captureEvent,0)==WAIT_OBJECT_0) {
            captureRequested=true;captureAttempts=0;
            log("Single-pair request armed on SDK Present.");
        }
        const uint64_t serial=++presentSerial;
        if(drawBeginNs)stream.timing_present(serial,drawBeginNs);
        const uint64_t live=liveGeneration.load();
        const auto now=GetTickCount64();
        // Route the transition first, so a new theatre request can copy
        // the original picture from this very Present.
        observeLetterbox(host,live,serial,now);
        if(theatreReady.load()){
            if(!useOpenXR)theatre.present(host,serial,log);
            else if(stream.needs_primary()){
                ++primaryChecks;
                flvr::preview::ReferenceFrame primary{};
                if(theatre.reference(host,primary,false))stream.primary(primary,serial);
                else if(GetTickCount64()-lastStatus>=2000)
                    log("OpenXR primary unavailable. Check the game window, SDR display and 8-bit RGBA/BGRA swapchain.");
            }else ++primaryBypassed;
        }
        if((live||useOpenXR) && now-lastStatus>=2000) {lastStatus=now;log(std::format("{} pairedOffscreenViews={} mismatchedSerials={} latestOffscreenSerial={} correspondingRendererSerial={} xrPrimaryChecks={} xrPrimaryBypassed={} xrNightScene={} xrNightPrimary={}",
            stream.status(),observedSchedulePairs,scheduleMismatch,lastSchedule,globalObserved,primaryChecks,primaryBypassed,nightRequest.scene,nightRequest.primary.serial)
            + " eyeStage=" + (live?eyeStage:"theatre"));}
        if((!captureRequested && !live) || !active.load()) return;
        if(captureRequested && ++captureAttempts>240) {captureRequested=false;log("No eligible same-generation Present pair in 240 frames.");if(!live)return;}
        // Duplicate desktop Presents have no new simulation tick to offer.
        // Keep size negotiation and explicit source capture independent.
        if(!captureRequested&&pairAtRequestedSize.load()&&advancingUpdate.load()==lastOffer)return;
        eyeStage="owner-lock";
        std::unique_lock lock(captureOwners,std::try_to_lock);
        if(!lock.owns_lock() || !active.load() || !globalsReady()) return;
        eyeStage="render-queue";
        // This Retail revision's queue row is locked by the presenting thread.
        // The SDK's older ZRenderDevice queue member overlaps its lock on this build.
        void* renderer{};
        if(!flvr::retail::snapshot(GetModuleHandleW(nullptr),0x5fbdca8,renderer) || !renderer) return;
        RTL_CRITICAL_SECTION renderLock{};
        ID3D12CommandQueue* queue{};
        const bool validQueue=flvr::retail::snapshot(renderer,0x4aaf688,renderLock) &&
            renderLock.RecursionCount>0 && reinterpret_cast<ULONG_PTR>(renderLock.OwningThread)==GetCurrentThreadId() &&
            flvr::retail::snapshot(renderer,0x4aaf6b0,queue) && queue;
        if(!validQueue) {
            if(captureRequested && (captureAttempts==1 || captureAttempts%60==0)) log(std::format(
                "Deferred single pair: Present thread {} queue-row owner {:p} recursion {}",GetCurrentThreadId(),renderLock.OwningThread,renderLock.RecursionCount));
            return;
        }
        if(queue->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT) return;
        // Bootstrap the XR optics independently of the first completed
        // offscreen frame. Submission still requires two matching fresh views.
        if(useOpenXR&&!eyeQueuePrepared)eyeQueuePrepared=stream.prepare_eye_queue(queue);
        eyeStage="textures";
        std::array<flvr::retail::OwnedOutput,2> owners{};
        std::array<ID3D12Resource*,2> colors{};
        std::array<int,2> layouts{};
        std::array<flvr::retail::SchedulerSelection,2> selection{};
        const auto tick=updates.load();
        const auto requested=renderExtent.load();
        for(unsigned i=0;i!=2;++i) {
            auto& o=owners[i];
            if(!flvr::retail::observe_owner(eyes[i].targetEntity,o) || o.desc.nWidth!=requested.width || o.desc.nHeight!=requested.height ||
               !flvr::retail::observe_layout(o,layouts[i]) ||
               (layouts[i]!=D3D12_BARRIER_LAYOUT_SHADER_RESOURCE && layouts[i]!=D3D12_BARRIER_LAYOUT_COPY_DEST) ||
               !flvr::retail::observe_selection(o,selection[i])) return;
            const auto actual=o.resource->GetDesc();
            if(actual.Width!=requested.width || actual.Height!=requested.height ||
               actual.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D || actual.Format!=DXGI_FORMAT_R11G11B10_FLOAT ||
               actual.DepthOrArraySize!=1 || actual.MipLevels!=1 || actual.SampleDesc.Count!=1)return;
            colors[i]=o.resource;
        }
        if(owners[0].graph==owners[1].graph || owners[0].destination==owners[1].destination ||
           owners[0].color==owners[1].color || colors[0]==colors[1] || updates.load()!=tick) return;
        logOwners(owners);
        pairAtRequestedSize.store(true);
        eyeStage="camera-selection";
        const auto gameUpdate=advancingUpdate.load();
        if(live && liveGeneration.load()==live && rigForPresent.load()!=0 && rigForPresent.load()==liveRig.load() && gameUpdate && gameUpdate!=lastOffer &&
           selection[0].active && selection[1].active && !selection[0].hidden && !selection[1].hidden &&
           selection[0].surfaceKind && selection[1].surfaceKind &&
           selectedCamera(eyes[0],selection[0].sourceHandle) && selectedCamera(eyes[1],selection[1].sourceHandle)) {
            uint64_t stampL{},stampR{},global{};
            eyeStage="serial";
            if(!flvr::retail::snapshot(owners[0].destination,0x130,stampL) || !flvr::retail::snapshot(owners[1].destination,0x130,stampR) ||
               !flvr::retail::snapshot(GetModuleHandleW(nullptr),0x5fbea48,global) || stampL!=stampR || !stampL) {
                ++scheduleMismatch;if(drawBeginNs)stream.timing_error();
            } else if(scheduleEpoch!=live || scheduleOwners!=colors || stampL<lastSchedule) {
                scheduleOwners=colors;scheduleEpoch=live;lastSchedule=stampL;
                log(std::format("Established per-destination OFFSCREEN serial baseline {} (renderer {})",stampL,global));
            } else if(stampL>lastSchedule && stream.offer(queue,colors,layouts,live,serial,gameUpdate,{stampL,stampR},global,
                        stampL>=opticsConfiguredAt.load()+2?appliedOptics.load():0,
                        referenceFor(host,live,serial,stampL,global,gameUpdate,now),drawBeginNs)) {
                lastSchedule=stampL;globalObserved=global;++observedSchedulePairs;
                eyeStage="offered";
                lastOffer=gameUpdate;
                if(loggedOwners!=colors) {
                    loggedOwners=colors;
                    log(std::format("Live owned pair offered: rig {} Present {} observing game update {}, queue {:p}, selected sources {:08x}/{:08x}, eye colors {:p}/{:p}, layouts {}/{}",
                        live,serial,gameUpdate,static_cast<void*>(queue),selection[0].sourceHandle,selection[1].sourceHandle,
                        static_cast<void*>(colors[0]),static_cast<void*>(colors[1]),layouts[0],layouts[1]));
                }
            }
        }
        if(!captureRequested || (nativeRequested && (!appliedOptics || !live || scheduleEpoch!=live ||
            scheduleOwners!=colors || lastSchedule<opticsConfiguredAt.load()+2)))return;
        captureRequested=false;
        try {
            wchar_t localAppData[32768]{};
            const auto len=GetEnvironmentVariableW(L"LOCALAPPDATA",localAppData,32768);
            if(!len || len>=32768) throw std::runtime_error("LocalAppData is unavailable");
            const auto folder=std::filesystem::path(localAppData)/L"FirstLightVR"/L"captures"/std::format("scene-{}-{}",GetCurrentProcessId(),GetTickCount64());
            std::filesystem::create_directories(folder);
            std::ofstream metadata(folder/"owner.json"); metadata.exceptions(std::ios::failbit|std::ios::badbit);
            metadata<<std::format("{{\n  \"pid\": {}, \"presentThread\": {}, \"update\": {}, \"queue\": \"{:p}\", \"eyes\": [\n",
                      GetCurrentProcessId(),GetCurrentThreadId(),tick,static_cast<void*>(queue));
            for(unsigned i=0;i!=2;++i) {
                const auto& o=owners[i];
                metadata<<std::format("    {{\"eye\": \"{}\", \"graph\": \"{:p}\", \"destination\": \"{:p}\", \"wrapper\": \"{:p}\", \"resource\": \"{:p}\", \"layout\": {}, \"width\": {}, \"height\": {}, \"engineFormat\": {}}}{}\n",
                           i?"right":"left",static_cast<void*>(o.graph),o.destination,static_cast<void*>(o.color),static_cast<void*>(o.resource),
                           layouts[i],o.desc.nWidth,o.desc.nHeight,unsigned(o.desc.eFormat),i?"":",");
            }
            metadata<<"  ],\n  \"scheduler\": [\n";
            for(unsigned i=0;i!=2;++i) {
                auto& st=selection[i];
                metadata<<std::format("    {{\"eye\": \"{}\", \"sourceHandle\": {}, \"visibilityDependencies\": {}, \"firstDependency\": {}, \"graphActive\": {}, \"forced\": {}, \"visibilityDisabled\": {}, \"surfaceKind\": {}}}{}\n",
                    i?"right":"left",st.sourceHandle,st.dependencies,st.firstDependency,st.active,st.forced,st.hidden,st.surfaceKind,i?"":",");
                uint64_t sampleEpoch{};
                if(flvr::retail::snapshot(owners[i].destination,0x130,sampleEpoch))log(std::format("Per-eye native OFFSCREEN serial {} {}",i,sampleEpoch));
                log(std::format("Present OFFSCREEN eye {} active={} dependencies={} forced={} hidden={} surface={} layout={}",
                    i,st.active,st.dependencies,st.forced,st.hidden,st.surfaceKind,layouts[i]));
            }
            metadata<<"  ]\n}\n"; metadata.close();
            log(std::format("One-shot SDK Present owner snapshot update {} queue {:p}, folder {}",tick,static_cast<void*>(queue),folder.string()));
            pendingReadback=flvr::capture::at_present(colors,layouts,queue,tick,folder);
        } catch(const std::exception& e) {log(std::format("Readback request failed: {}",e.what()));}
    }

    void startTheatre(const std::filesystem::path& game) {
        if(HANDLE existing=OpenMutexW(SYNCHRONIZE,FALSE,std::format(L"Local\\FirstLightVR.Theatre.{}",GetCurrentProcessId()).c_str())){
            CloseHandle(existing);return;
        }
        const auto dir=game.parent_path()/L"FirstLightVR";
        const auto exe=dir/L"FirstLightVR.exe";
        if(GetFileAttributesW(exe.c_str())==INVALID_FILE_ATTRIBUTES) {
            log("Theatre companion missing. Run scripts/manage-camera.ps1 Install.");return;
        }
        auto command=std::format(LR"("{}" --game-pid {})",exe.wstring(),GetCurrentProcessId());
        if(GetSettingBool("rendering","compact_desktop",false))command+=L" --compact-desktop";
        STARTUPINFOW startup{sizeof(startup)};PROCESS_INFORMATION info{};
        if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,dir.c_str(),&startup,&info)) {
            log(std::format("Theatre launch failed with Windows error {}",GetLastError()));return;
        }
        CloseHandle(info.hThread);theatreClient=info.hProcess;
    }
    void superviseTheatre(){
        const auto now=GetTickCount64();
        if(theatreGameFile.empty() || now<nextTheatreCheck)return;
        nextTheatreCheck=now+2000;
        if(theatreClient){
            if(WaitForSingleObject(theatreClient,0)==WAIT_TIMEOUT)return;
            DWORD code{};
            const bool unexpected=GetExitCodeProcess(theatreClient,&code)&&code!=0;
            CloseHandle(theatreClient);theatreClient=nullptr;
            if(!unexpected){theatreGameFile.clear();return;}
            log(std::format("Theatre companion exited with code {}; retry in {} ms",code,restartDelayMs));
            nextTheatreCheck=now+restartDelayMs;
            restartDelayMs=std::min(restartDelayMs*2,30000u);
            return;
        }
        startTheatre(theatreGameFile);
    }
    void OnEngineInitialized() override {
        if (registered) return;
        wchar_t path[32768]{}; const auto length=GetModuleFileNameW(nullptr,path,32768);
        if(!length || length>=32768) return;
        useOpenXR=GetSettingBool("rendering","openxr",true);
        if(useOpenXR){
            // Two installs of the same DesktopPlus layer can both wrap the
            // session. Opt out per process, leaving the desktop untouched.
            if(GetSettingBool("rendering","disable_desktopplus",false)&&
               SetEnvironmentVariableW(L"DESKTOPPLUS_DISABLE_OPENXR_LAYER",L"1"))
                log("Disabled DesktopPlus OpenXR layer for this process.");
            // The bridge can intercept xrEndFrame even with generation disabled.
            // Use its manifest opt-out only in this game process.
            if(GetSettingBool("rendering","disable_ofxr_bridge",true) &&
               !GetEnvironmentVariableW(L"XRFG_DISABLE_OFXR_BRIDGE",nullptr,0)){
                if(SetEnvironmentVariableW(L"XRFG_DISABLE_OFXR_BRIDGE",L"1"))
                    log("Requested native OpenXR without OFXR Bridge.");
                else log("Could not disable OFXR Bridge.");
            }
            const auto settings=flvr::preview::RenderResolution::settings(
                GetSettingInt("rendering","render_width",0),GetSettingInt("rendering","render_height",0),
                GetSettingDouble("rendering","render_scale",1.0));
            inputWidth=int(settings.base.width);inputHeight=int(settings.base.height);inputScale=float(settings.scale);
            stream.use_openxr(settings);
            showHud=GetSettingBool("rendering","show_hud",true);
            stream.show_hud(showHud);
            log("Using native OpenXR for the theatre and same-frame stereo. No OpenVR companion.");
        }else if(!theatreStarted) {theatreGameFile=path;startTheatre(theatreGameFile);theatreStarted=true;}
        if(flvr::inspect_retail(path)==flvr::NativeCompatibility::UnrecognizedBuild) {
            log("Unsupported scene renderer revision. Native stereo disabled.");return;
        }
        auto* g = SDK()->Globals();
        auto* f = SDK()->Functions();
        auto* h = SDK()->Hooks();
        // Runs independently of player presence, eye rig construction or stereo activation.
        try {theatre.start();theatreReady.store(true);}
        catch(const std::exception& ex){log(std::string("Native theatre unavailable: ")+ex.what());}
        if (!g || !f || !h || !g->LocalPlayerData || reinterpret_cast<uintptr_t>(g->GameLoopManager)!=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x5e1acc0 || !g->GameLoopManager || !g->GameLoopManager->m_pFrameUpdates ||
            !g->EntityManager || !g->ResourceManager || !g->ResourceContainer || !g->EntitySlotMetadata ||
            !f->ZResourceManager_UninstallResource || !f->ZResourceManager_UninstallResource->Exists() ||
            !g->TypeRegistry || !g->CameraManagerMain || !g->MemoryManager ||
            !h->ZEntitySceneContext_ClearScene ||
            !f->ZCameraManagerMain_GetActiveMainCamera || !f->ZCameraManagerMain_GetActiveMainCamera->Exists() ||
            !f->ZEntityManager_NewEntity || !f->ZEntityManager_NewEntity->Exists() ||
            !f->ZEntityManager_DeleteEntity || !f->ZEntityManager_DeleteEntity->Exists() ||
            !f->SEntityCreateInfo_SEntityCreateInfo || !f->SEntityCreateInfo_SEntityCreateInfo->Exists() ||
            !f->SetPropertyValue || !f->SetPropertyValue->Exists() ||
            !f->ZUpdateEventContainer_AddDelegate || !f->ZUpdateEventContainer_AddDelegate->Exists() ||
            !f->ZUpdateEventContainer_RemoveDelegate || !f->ZUpdateEventContainer_RemoveDelegate->Exists()) {
            log("Required SDK interfaces unavailable for this game build.");
            return;
        }
        if(!flvr::offscreen::install()){log(std::format("Scene destination request unavailable: {}. Theatre remains available.",flvr::offscreen::failure));return;}
        if(GetSettingBool("rendering","frame_timing",false)){
            try{
                wchar_t local[32768]{};
                const auto len=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
                if(len&&len<32768&&stream.configure_timing(std::filesystem::path(local)/L"FirstLightVR"/L"timings")){
                    timingRequest=CreateEventW(nullptr,FALSE,FALSE,std::format(L"Local\\FirstLightPacing-{}",GetCurrentProcessId()).c_str());
                    timingEnabled=true;
                    log("Frame timing is armed. Ctrl+Shift+F6 records a fixed 30-second window.");
                }else log("Frame timing unavailable. Stereo remains enabled.");
            }catch(...){log("Frame timing setup failed.");}
        }
        if(theatreReady.load()&&GetSettingBool("rendering","letterbox_theatre",useOpenXR)) {
            letterboxEnabled=true;
            log("Experimental SDR letterbox theatre detection enabled.");
        }
        parkMenus=GetSettingBool("rendering","park_menu_cameras",false);
        monitorMenus=parkMenus||GetSettingBool("rendering","measure_menu_cameras",false);
        fitEnabled=GetSettingBool("rendering","fit_eye_bounds",false);
        alignMeter=fitEnabled||GetSettingBool("rendering","match_eye_meter",false);
        h->ZEntitySceneContext_ClearScene->AddDetour(this, onClear);
        if(useOpenXR&&letterboxEnabled.load()&&h->ZTemplateEntityFactory_ConfigureEntity){
            h->ZTemplateEntityFactory_ConfigureEntity->AddDetour(this,onConfigured);
            watchChoices=true;
        }
        ZMemberDelegate<SceneCamera, void(const SGameUpdateEvent&)> delegate(this, &SceneCamera::update);
        g->GameLoopManager->RegisterFrameUpdate(delegate, 1, EUpdateMode::eUpdateAlways);
        control=CreateEventW(nullptr,FALSE,FALSE,std::format(L"Local\\FirstLightSceneStereo-{}",GetCurrentProcessId()).c_str());
        captureEvent=CreateEventW(nullptr,FALSE,FALSE,std::format(L"Local\\FirstLightOwnedReadback-{}",GetCurrentProcessId()).c_str());
        nativeRequested.store(GetSettingBool("rendering","headset_density",useOpenXR));
        const bool requestedMeter=GetSettingBool("rendering","reference_exposure",false);
        if(useOpenXR){
            nightStereo.store(GetSettingBool("rendering","night_stereo",false));
            automaticNight.store(!nightStereo.load()&&letterboxEnabled.load()&&GetSettingBool("rendering","auto_night",true));
            if(automaticNight.load())log("OpenXR automatic night metering enabled for Malta and Pepper.");
            if(requestedMeter)log("Ignoring reference_exposure in OpenXR after a device loss during testing.");
            log(nightStereo.load()?"OpenXR stereo exposure offset -2.25 EV.":"OpenXR stereo exposure offset 0 EV.");
        }
        if(theatreReady.load()&&flvr::preview::allowReferenceMeter(useOpenXR,requestedMeter)&&h->UpdateStreamlineConstants){
            h->UpdateStreamlineConstants->AddDetour(this,projectionCallback);
            referenceEnabled=true;
            log("Experimental shared SDR metering enabled for matching main and eye views.");
        }
        listen(true);
        registered = true;
        log("Scene stereo is armed. F9 toggles gameplay stereo. Ctrl+Shift+F7 saves the current eye sources.");
    }
    ~SceneCamera() override {
        if(theatreClient)CloseHandle(theatreClient);
        if (!registered) return;
        if(referenceEnabled.exchange(false))SDK()->Hooks()->UpdateStreamlineConstants->RemoveDetoursWithContext(this);
        listen(false);
        flvr::offscreen::close();
        selectLive(0);
        stream.stop();
        ZMemberDelegate<SceneCamera, void(const SGameUpdateEvent&)> delegate(this, &SceneCamera::update);
        SDK()->Globals()->GameLoopManager->UnregisterFrameUpdate(delegate, 1, EUpdateMode::eUpdateAlways);
        if(watchChoices)SDK()->Hooks()->ZTemplateEntityFactory_ConfigureEntity->RemoveDetoursWithContext(this);
        SDK()->Hooks()->ZEntitySceneContext_ClearScene->RemoveDetoursWithContext(this);
        clear();
        if(control)CloseHandle(control);
        if(captureEvent)CloseHandle(captureEvent);
        if(timingRequest)CloseHandle(timingRequest);
        if(pendingReadback.valid()) {
            try {log(pendingReadback.get());} catch (const std::exception& e) {log(e.what());}
        }
    }
};
}

DEFINE_ZKNT_PLUGIN(SceneCamera)
