// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace flvr::preview {
// Sample only on the game thread. A closed stereo gate, a zero delta, or an
// elapsed timeout alone is insufficient evidence of work in a visible menu.
enum class MenuKind { none, pause, loadout };
struct MenuSample {
    uint64_t rig{},request{},output{},present{},shown{},renderer{};
    std::array<uint64_t,2> rendered{};
    std::array<uintptr_t,2> owners{};
    bool valid() const {
        if(!rig||!request||!output||!shown||shown>present||present-shown>12||
           !owners[0]||!owners[1]||owners[0]==owners[1]||
           !renderer||!rendered[0]||rendered[0]!=rendered[1])return false;
        const auto epoch=rendered[0];
        return (renderer>=epoch?renderer-epoch:epoch-renderer)<=1;
    }
    bool follows(const MenuSample& last) const {
        return rig==last.rig && request==last.request && output==last.output &&
            owners==last.owners && present>last.present && shown>last.shown &&
            renderer>last.renderer && rendered[0]>last.rendered[0];
    }
};
struct IdleProof {
    uint64_t elapsedMs{},firstEpoch{},lastEpoch{},firstShown{},lastShown{};
    unsigned samples{};
};
class TheatreIdle {
    static constexpr uint64_t interval=250, gapLimit=600, minimumMs=3000;
    MenuKind current{};
    uint64_t last{},start{};
    MenuSample first{},previous{};
    unsigned samples{};
    bool reported{};
public:
    void cancel(){if(current!=MenuKind::none)*this={};}
    // Returns a proof only once per uninterrupted visit to a specific menu.
    // Samples describe two bound camera destinations AND the actual native
    // theatre texture acknowledged by this game's companion.
    template<class Read>
    std::optional<IdleProof> update(MenuKind kind,uint64_t now,Read read){
        if(kind==MenuKind::none){cancel();return {};}
        if(kind==current&&reported)return {};
        if(kind!=current||now<last||now-last>gapLimit){
            cancel();current=kind;last=now;
            return {};
        }
        if(now-last<interval)return {};
        last=now;
        const MenuSample next=read();
        if(!next.valid()){samples=0;return {};}
        if(!samples||!next.follows(previous)){
            first=next;start=now;samples=0;
        }
        ++samples;
        previous=next;
        if(samples<9||now-start<minimumMs)return {};
        reported=true;
        return IdleProof{now-start,first.rendered[0],next.rendered[0],first.shown,next.shown,samples};
    }
};
} // namespace flvr::preview
