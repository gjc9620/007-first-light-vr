// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "choice_signal.hpp"
#include "yacht_checkpoint.hpp"
#include "owned_output.hpp"
#include <Glacier/ZEntity.hpp>
#include <Glacier/ZKntGameProgressionManager.hpp>
#include <algorithm>
#include <array>
#include <format>
#include <mutex>
#include <string_view>

namespace flvr::retail {
// Retail 1.4.0. Only collect known conversation handlers, never all
// entities or UI objects. No writes to the game or calls to UI getters.
class ConversationChoices {
    struct Layout {
        std::uint64_t factory;
        unsigned count,used;
        std::array<unsigned,5> indices;
    };
    static constexpr Layout layouts[]{
        {0x0154DCAB1C530A2Bull,183,1,{154}},
        {0x019F0ACA165D9B6Bull,10,1,{0}},
        {0x01F4165AB4A62D09ull,4992,4,{2440,2463,2468,2474}},
        {0x01539FDD59C8F45Eull,896,5,{251,252,253,254,255}},
    };
    static constexpr std::uint64_t handler=0x01D282C24D7CC8D8ull;
    std::array<ZEntityRef,64> refs{};
    std::size_t size{};
    std::mutex guard;
    letterbox::ChoiceSignal signal,yacht,ice,training,trainingPlay,office,titled,pepper,arrival,water;
    std::uint64_t nextCheck{},lastLive{};
    bool reported{};

    static bool visible(const ZEntityRef& ref) {
        const auto* type=ref.GetEntity()->GetType();
        const auto* field=type?type->FindProperty(Hash::Crc32("m_isShown")):nullptr;
        if(!field||!field->m_pPropertyInfo||field->m_nPropertyOffset<0||field->m_nPropertyOffset>=4096)return false;
        const auto* info=field->m_pPropertyInfo;
        if((info->m_Flags&EPropertyInfoFlags::E_HAS_GETTER_SETTER)||!info->m_Type)return false;
        const auto* scalar=info->m_Type->GetTypeInfo();
        if(!scalar||scalar->m_nTypeSize!=1||!scalar->pszTypeName||
           std::string_view(scalar->pszTypeName)!="bool")return false;
        std::uint8_t value{};
        return snapshot(ref.m_pObj,field->m_nPropertyOffset,value)&&value==1&&ref.IsValid();
    }
public:
    void collect(ZTemplateEntityFactory* factory,ZEntityType** root) {
        if(!factory||!root)return;
        const auto id=factory->m_ridResource.GetID();
        const auto* layout=std::ranges::find(layouts,id,&Layout::factory);
        if(layout==std::end(layouts)||factory->m_pFactories.size()!=layout->count)return;
        const auto* g=SDK()->Globals();
        if(!g||!g->ResourceContainer||!*g->ResourceContainer)return;
        const auto resource=factory->m_blueprintResource.m_ResourceIndex.val;
        const auto& resources=(*g->ResourceContainer)->m_resources;
        if(resource<0||!resources.begin()||std::size_t(resource)>=resources.size())return;
        auto* blueprint=factory->m_blueprintResource.GetResource();
        if(!blueprint||blueprint->GetSubEntitiesCount()!=layout->count)return;
        std::lock_guard lock(guard);
        for(unsigned i=0;i<layout->used&&size<refs.size();++i){
            const auto index=layout->indices[i];
            const auto* part=factory->m_pFactories[index];
            if(!part||!part->IsCppEntityFactory()||
               static_cast<const ZCppEntityFactory*>(part)->m_ridResource.GetID()!=handler)continue;
            ZEntityRef ref(blueprint->GetSubEntity(root,index));
            if(!ref.m_pObj)continue;
            const auto duplicate=[&](const ZEntityRef& other){
                return ref.m_pObj==other.m_pObj&&ref.m_Packed==other.m_Packed;
            };
            if(std::none_of(refs.begin(),refs.begin()+size,duplicate))refs[size++]=ref;
        }
    }
    void reset() {
        std::lock_guard lock(guard);
        size=0;
        reported=false;
        nextCheck=lastLive=0;
        signal.publish(0,0,false);
        yacht.publish(0,0,false);
        ice.publish(0,0,false);
        training.publish(0,0,false);
        trainingPlay.publish(0,0,false);
        office.publish(0,0,false);
        titled.publish(0,0,false);
        arrival.publish(0,0,false);
        water.publish(0,0,false);
        pepper.publish(0,0,false);
    }
    void update(std::uint64_t live,std::uint64_t now) {
        std::unique_lock lock(guard);
        if(lastLive==live&&now<nextCheck)return;
        lastLive=live;
        nextCheck=now+32;
        bool shown=false;
        auto cinematic=letterbox::Checkpoint::unknown;
        const auto* g=SDK()->Globals();
        if(live&&g&&g->EntitySlotMetadata&&*g->EntitySlotMetadata){
            if(const auto* manager=g->KntGameProgressionManager) {
                using Ref=TEntityRef<ZKntCheckpointEntity>;
                cinematic=letterbox::yacht_checkpoint<Ref,SEntitySlotMetadata,ZEntityType>(
                    &manager->m_rCurrentCheckpointEntity,*g->EntitySlotMetadata,offsetof(ZEntityType,m_nEntityID),
                    [](const void* base,std::size_t offset,auto& value){return snapshot(base,offset,value);});
            }
            for(std::size_t i=0;i<size;){
                if(!refs[i].IsValid()){refs[i]=refs[--size];continue;}
                if(!shown)shown=visible(refs[i]);
                ++i;
            }
        }
        signal.publish(live,now,shown);
        letterbox::publish_checkpoint(yacht,live,now,cinematic);
        letterbox::publish_checkpoint(water,live,now,cinematic,letterbox::Checkpoint::underwater);
        letterbox::publish_checkpoint(arrival,live,now,cinematic,letterbox::Checkpoint::arrival);
        letterbox::publish_checkpoint(titled,live,now,cinematic,letterbox::Checkpoint::titled);
        letterbox::publish_checkpoint(pepper,live,now,cinematic,letterbox::Checkpoint::pepper);
        letterbox::publish_checkpoint(office,live,now,cinematic,letterbox::Checkpoint::office);
        letterbox::publish_checkpoint(training,live,now,cinematic,letterbox::Checkpoint::training);
        letterbox::publish_checkpoint(trainingPlay,live,now,cinematic,letterbox::Checkpoint::trainingPlay);
        letterbox::publish_checkpoint(ice,live,now,cinematic,letterbox::Checkpoint::ice);
        if(live&&size&&!reported){
            reported=true;
            const auto count=size;
            lock.unlock();
            SDK()->Log(spdlog::level::info,std::format("[FirstLightSceneStereo] Tracking {} conversation handlers.",count));
        }
    }
    bool active(std::uint64_t live) const {return signal.fresh(live,[]{return GetTickCount64();});}
    bool yacht_active(std::uint64_t live) const {return yacht.fresh(live,[]{return GetTickCount64();});}
    bool clover_water(std::uint64_t live) const {return water.fresh(live,[]{return GetTickCount64();});}
    bool basic_arrival(std::uint64_t live) const {return arrival.fresh(live,[]{return GetTickCount64();});}
    bool titled_intro(std::uint64_t live) const {return titled.fresh(live,[]{return GetTickCount64();});}
    bool pepper_drive(std::uint64_t live) const {return pepper.fresh(live,[]{return GetTickCount64();});}
    bool office_intro(std::uint64_t live) const {return office.fresh(live,[]{return GetTickCount64();});}
    bool malta_play(std::uint64_t live) const {return trainingPlay.fresh(live,[]{return GetTickCount64();});}
    bool malta_intro(std::uint64_t live) const {return training.fresh(live,[]{return GetTickCount64();});}
    bool ice_finale(std::uint64_t live) const {return ice.fresh(live,[]{return GetTickCount64();});}
};
}
