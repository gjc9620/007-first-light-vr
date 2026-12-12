// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace flvr {
// A dashboard open and close can both arrive between two polls while
// Windows keeps the game foreground. Treat that as a focus loss as well.
template<class Visible>
bool recenter_focus(bool gameActive,bool dashboardChanged,Visible visible) {
    return gameActive&&!dashboardChanged&&!visible();
}

class RecenterButtons {
    static constexpr uint64_t doublePressMs=450;
    struct Pad {
        uint64_t probeAfter{};
        std::optional<uint64_t> first;
        bool connected{},down{};
    };
    std::array<Pad,4> pads{};
    uint64_t sampled{};
    bool previousFocus{};
public:
    bool connected() const noexcept {
        for(const auto& pad:pads)if(pad.connected)return true;
        return false;
    }
    // Read returns nullopt when disconnected. No game input is written,
    // remapped or consumed. Button edges never span slots or focus changes.
    template<class Read>
    bool poll(bool focused,uint64_t ms,Read read){
        if(!focused||ms<sampled){
            pads={};previousFocus=false;
            return false;
        }
        if(previousFocus&&ms-sampled<8)return false;
        previousFocus=true;sampled=ms;
        bool recenter=false;
        for(unsigned i=0;i<pads.size();++i){
            auto& pad=pads[i];
            if(ms<pad.probeAfter)continue;
            const std::optional<bool> down=read(i);
            if(!down){
                pad={};pad.probeAfter=ms+1000;
                continue;
            }
            if(pad.first&&ms-*pad.first>doublePressMs)pad.first.reset();
            // If a pad is already held at connection or when returning from
            // another app, require a release before counting a new press.
            if(pad.connected&&*down&&!pad.down){
                if(pad.first){recenter=true;pad.first.reset();}
                else pad.first=ms;
            }
            pad.connected=true;pad.down=*down;
        }
        return recenter;
    }
};

// Keep a request briefly if tracking is recovering. Losing focus cancels
// pending requests. Initial placement remains independent of game focus.
class PendingCenter {
    std::optional<uint64_t> requested;
public:
    template<class Place>
    void update(bool ready,bool foreground,bool pressed,uint64_t now,Place place){
        if(!foreground||(requested&&(now<*requested||now-*requested>1500)))requested.reset();
        if(pressed&&foreground)requested=now;
        if((!ready||requested)&&place())requested.reset();
    }
};
struct ScreenPlacement {
    float x,z,tx,ty,tz;
};
inline std::optional<ScreenPlacement> upright_screen(float x,float z,float tx,float ty,float tz) noexcept {
    if(!std::isfinite(tx)||!std::isfinite(ty)||!std::isfinite(tz))return {};
    const float length=std::hypot(x,z);
    if(!std::isfinite(length)||length<.05f)return {};
    x/=length;z/=length;
    return ScreenPlacement{x,z,tx-2.4f*x,ty,tz-2.4f*z};
}
} // namespace flvr
