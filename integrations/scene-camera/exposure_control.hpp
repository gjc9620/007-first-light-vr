// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace flvr::preview {
struct MeterReading {
    float target{},accepted{},raw{},reason{};
    bool valid() const noexcept {
        return accepted==1.f&&reason==0.f&&std::isfinite(raw)&&std::isfinite(target)&&
               target>=-3.f&&target<=1.5f&&std::abs(target-std::clamp(raw,-3.f,1.5f))<.001f;
    }
};
static_assert(sizeof(MeterReading)==16);

// The legacy exposure never includes this adjustment. A reading is an absolute
// offset from that exposure, so it cannot feed back into the next measurement.
class ExposureControl {
    uint64_t lastTick{},observed{},lastSerial{};
    float ev{},target{},previous{};
    bool candidate{};
public:
    static constexpr uint64_t expiryMs=400;
    void reset() noexcept {*this={};}
    void invalidate() noexcept {candidate=false;target=0;}
    // Frames can finish several render ticks after capture. Never revive an
    // older valid reading after a newer rejection or a break in the sequence.
    bool observe(uint64_t serial,uint64_t captured,uint64_t now,MeterReading r) noexcept {
        if(!serial||serial<=lastSerial)return false;
        lastSerial=serial;
        if(captured>now||now-captured>expiryMs||captured<observed||!r.valid()){
            invalidate();return false;
        }
        const bool stable=candidate&&captured>observed&&captured-observed<=expiryMs&&
                          previous*r.target>0.f&&std::abs(previous-r.target)<=.8f;
        observed=captured;
        previous=r.target;
        candidate=true;
        target=stable?r.target:0.f;
        return true;
    }
    float tick(uint64_t now) noexcept {
        if(lastTick&&(now<lastTick||now-lastTick>expiryMs)){reset();lastTick=now;return 1.f;}
        if(candidate&&(now<observed||now-observed>expiryMs))invalidate();
        const float dt=lastTick?float(now-lastTick)*.001f:0.f;
        lastTick=now;
        const float rate=4.f*dt;
        ev+=std::clamp((target-ev)*(1.f-std::exp(-7.f*dt)),-rate,rate);
        if(std::abs(ev)<.0001f)ev=0;
        return std::exp2(ev);
    }
    float stops() const noexcept {return ev;}
};
} // namespace flvr::preview
