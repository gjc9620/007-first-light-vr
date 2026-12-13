// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "choice_signal.hpp"
#include <cstddef>
#include <cstdint>

namespace flvr::letterbox {
// Buttercup_Cine_Start. The adjacent playable mission may be preloaded
// at the same time, so scene membership alone cannot select theatre.
inline constexpr std::uint64_t yachtStart=0x6AE5B97AD46E5A95ull;
// Orchid_Outside_End_Cine opens on a short full-screen ice view.
inline constexpr std::uint64_t iceFinale=0xCCBF973F37AE3838ull;
// Lotus_Adv_Training_Malta_CTF_Start includes a dim title sequence.
inline constexpr std::uint64_t maltaStart=0xAAF3B21F5FBD77A9ull;
// Lotus_Adv_Training_Malta_CTF_Start_PostCine. Metering only, never a film hold.
inline constexpr std::uint64_t maltaPostCine=0x8F5F746327E63AEBull;
// Poppy_Cinematic also leads to a playable drive. Only protect startup.
inline constexpr std::uint64_t officeStart=0x7210B8BBC3F284EEull;
// The arrival title can overlap either end of the basic training handoff.
inline constexpr std::uint64_t basicIntro=0xF1128C2BE8317E6Dull;
inline constexpr std::uint64_t meetMonroe=0x7197698228B81CEDull;
// Lotus_Nightclub_Start and Ivy_Security_Start end their opening
// films with a title on the original screen, absent from the eye cameras.
inline constexpr std::uint64_t nightclubStart=0xB51B200E36CD0C43ull;
inline constexpr std::uint64_t holdingCellsStart=0x828517D28643E9F0ull;
// Pepper_Mood_Drive_Start. The checkpoint alone never determines exposure.
inline constexpr std::uint64_t pepperStart=0xD37869E5BB0F2AD5ull;
// Checkpoint membership only enables the original-screen close-up test.
inline constexpr std::uint64_t cloverIntro=0x9213718722CDA243ull;
inline constexpr std::uint64_t cloverWater=0xD3775AC1C8BA0BB4ull;
enum class Checkpoint { unknown, yacht, ice, training, office, titled, pepper, trainingPlay, arrival, underwater, other };

// Require an actual primary sample to start. Once identified, the
// checkpoint keeps the hold across asynchronous readback gaps on the
// same primary. Never carry it to a new swap chain or another session.
inline bool yacht_hold(bool freshCheckpoint,bool recentPrimary,bool samePrimary,bool holding) {
    return freshCheckpoint&&(recentPrimary||(samePrimary&&holding));
}

// A failed read cannot create or refresh a hold. Tolerate a single
// missed poll within the original lifetime, but release on a known exit.
inline void publish_checkpoint(ChoiceSignal& signal,std::uint64_t live,std::uint64_t now,Checkpoint state,
                               Checkpoint target=Checkpoint::yacht) {
    if(!live||state!=Checkpoint::unknown)signal.publish(live,now,state==target);
}

// Match the SDK's ZEntityImpl::GetType for both direct and relative types.
// All loads from game memory, including slot validation, go through read.
// No virtual calls on a potentially retiring checkpoint.
template<class Ref,class Slot,class Type,class Read>
Checkpoint yacht_checkpoint(const Ref* current,const Slot* slots,std::size_t idOffset,Read read) {
    if(!current||!slots)return Checkpoint::unknown;
    Ref first{},last{};
    if(!read(current,0,first)||!first.m_pInterfaceRef)return Checkpoint::unknown;
    const auto& ref=first.m_entityRef;
    if(!ref.m_pObj||ref.m_EntityIndex>=0x100000u)return Checkpoint::unknown;
    Slot slot{};
    const auto valid=[&] {
        return read(slots,sizeof(Slot)*ref.m_EntityIndex,slot)&&slot.GetGeneration()==ref.m_Validation;
    };
    if(!valid())return Checkpoint::unknown;
    std::intptr_t tag{};
    if(!read(ref.m_pObj,0,tag)||!tag)return Checkpoint::unknown;
    auto* type=reinterpret_cast<const Type*>(tag);
    if(tag&1) {
        const auto address=reinterpret_cast<std::uintptr_t>(ref.m_pObj)+(tag>>1);
        if(!read(reinterpret_cast<const void*>(address),0,type)||!type)return Checkpoint::unknown;
    }
    std::uint64_t id{};
    if(!read(type,idOffset,id)||!valid()||!read(current,0,last)||
       first.m_pInterfaceRef!=last.m_pInterfaceRef||ref.m_pObj!=last.m_entityRef.m_pObj||
       ref.m_Packed!=last.m_entityRef.m_Packed)return Checkpoint::unknown;
    if(id==nightclubStart||id==holdingCellsStart)return Checkpoint::titled;
    if(id==cloverIntro||id==cloverWater)return Checkpoint::underwater;
    if(id==basicIntro||id==meetMonroe)return Checkpoint::arrival;
    if(id==pepperStart)return Checkpoint::pepper;
    if(id==officeStart)return Checkpoint::office;
    if(id==maltaStart)return Checkpoint::training;
    if(id==maltaPostCine)return Checkpoint::trainingPlay;
    if(id==iceFinale)return Checkpoint::ice;
    return id==yachtStart?Checkpoint::yacht:Checkpoint::other;
}
}
