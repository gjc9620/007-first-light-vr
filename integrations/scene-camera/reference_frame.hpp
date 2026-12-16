// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "night_meter.hpp"
#include "tracked_head.hpp"
#include <array>
#include <cmath>
#include <cstdint>

struct IDXGISwapChain3;
struct ID3D12CommandQueue;

namespace flvr::preview {
// The optional SDR reference path has caused device loss in a Retail
// OpenXR session. Do not install its view hook or publish a reference there.
constexpr bool allowReferenceMeter(bool openXR,bool requested) noexcept {
    return !openXR && requested;
}

// Identifies a renderer callback between two consecutive SDK Presents.
// Never extrapolate a projection across a cut, rig change or missed Present.
struct PrimaryProjection {
    uint64_t generation{},epoch{},present{},camera{},ms{};
    float vfov{},aspect{};
    static PrimaryProjection decode(const std::array<float,16>& p,uint64_t rig,uint64_t native,
                                    uint64_t serial,uint64_t source,uint64_t now) noexcept {
        for(float x:p)if(!std::isfinite(x))return {};
        if(!rig||!native||!serial||!source||p[0]<=0||p[5]<=0||p[14]<=0||
           std::abs(p[11]+1)>1.e-4f||std::abs(p[15])>1.e-6f)return {};
        for(int i:{1,2,3,4,6,7,12,13})if(std::abs(p[i])>1.e-4f)return {};
        // Permit sub-pixel jitter but not an off-axis or cropped projection.
        if(std::abs(p[8])>.005f||std::abs(p[9])>.005f)return {};
        const float fov=114.591559f*std::atan(1.f/p[5]),ratio=p[5]/p[0];
        if(fov<10.f||fov>150.f||ratio<.5f||ratio>4.f)return {};
        return {rig,native,serial,source,now,fov,ratio};
    }
    bool matches(uint64_t rig,uint64_t native,uint64_t serial,uint64_t source,uint64_t now) const noexcept {
        return generation&&generation==rig&&epoch==native&&present==serial&&camera==source&&
               now>=ms&&now-ms<=100;
    }
};

struct ReferenceFrame {
    bool enabled{},requested{};
    uint64_t camera{};
    PrimaryProjection view{};
    // Borrowed for this offer() only. Neither the swap nor a back buffer
    // may be passed to background initialization or retained across Present.
    IDXGISwapChain3* swap{};
    ID3D12CommandQueue* queue{};
    unsigned width{},height{};
    // Snapshot once per pair. Never grade the original screen or combine
    // the manual night setting with the optional reference meter.
    bool nightStereo{};
    uint64_t fullPrimarySerial{};
    night::Request nightRequest{};
    HeadSample head{};
    float stereoScale(float automatic) const noexcept {
        return nightStereo ? 0.210224104f : automatic; // 2^(-2.25)
    }
    bool usable(uint64_t rig,uint64_t epoch,uint64_t serial,uint64_t now) const noexcept {
        return enabled&&requested&&swap&&queue&&width&&height&&
            view.matches(rig,epoch,serial,camera,now)&&
            std::abs(view.aspect*float(height)/float(width)-1.f)<.01f;
    }
};
} // namespace flvr::preview
