// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "eye_density.hpp"
#include "headset_projection.hpp"
#include <cmath>

namespace flvr::preview {
struct OpticalExtent {
    EyeExtent standard{},fitted{};
    std::array<uint32_t,2> meter_inset(EyeExtent active) const {
        if(active!=standard||!fitted.pixels()||fitted.width>standard.width||fitted.height>standard.height)
            return {};
        return {(standard.width-fitted.width)/2,(standard.height-fitted.height)/2};
    }
};

// Derive both sizes from the same reference optical profile, regardless of the
// current render target. Basing the next size on the fitted profile itself
// would make resolution negotiation depend on the last camera rebuild.
inline OpticalExtent optical_extent(const HeadsetOptics& optics,uint64_t availablePixels) {
    constexpr float standardAspect=15.f/11.f;
    CameraProfile full{};
    if(!make_profile(optics,standardAspect,standardAspect,full))return {};
    const auto standard=recommended_extent(full.recommendedSourceWidth,full.recommendedSourceHeight,availablePixels);
    // One shared, centered frustum. Discard only complete rows or columns
    // outside BOTH optical rectangles. A 4-pixel-aligned extent has integer
    // center offsets and preserves the phase of the original pixel grid.
    double x=.5,y=.5;
    for(const auto& b:full.bounds){
        x=std::min({x,double(b.uMin),1.-double(b.uMax)});
        y=std::min({y,double(b.vMin),1.-double(b.vMax)});
    }
    const auto inset=[](uint32_t size,uint32_t minimum,double margin){
        constexpr double guard=8.,precision=.0005;
        const auto whole=uint32_t(std::max(0.,std::floor(margin*size-guard+precision)));
        return std::min(whole,(size-minimum)/2)&~1u;
    };
    const auto dx=inset(standard.width,balanced.width,x),dy=inset(standard.height,balanced.height,y);
    const EyeExtent fitted{standard.width-2*dx,standard.height-2*dy};
    if(fitted==standard)return {standard,standard};
    CameraProfile smaller{};
    const float aspect=float(fitted.width)/fitted.height;
    if(!make_profile(optics,aspect,aspect,smaller))return {standard,standard};
    // Recompute the actual submitted UV rectangle from the chosen projection.
    // A valid fit is precisely a whole-pixel translation in texture space.
    for(unsigned eye=0;eye<2;++eye){
        const auto& before=full.bounds[eye];
        const auto& after=smaller.bounds[eye];
        const auto close=[](double a,double b){return std::abs(a-b)<.005;};
        if(!close(double(before.uMin)*standard.width,double(after.uMin)*fitted.width+dx)||
           !close(double(before.uMax)*standard.width,double(after.uMax)*fitted.width+dx)||
           !close(double(before.vMin)*standard.height,double(after.vMin)*fitted.height+dy)||
           !close(double(before.vMax)*standard.height,double(after.vMax)*fitted.height+dy))
            return {standard,standard};
    }
    return {standard,fitted};
}

// If a game build rejects a new aspect, retry the full recommendation at
// the same density before allowing the existing Balanced recovery policy.
struct FitSelection {
    bool suppressed{};
    std::optional<EyeExtent> fullSize;
    void reset(){suppressed=false;fullSize.reset();}
    EyeExtent choose(const OpticalExtent& plan) const {
        return suppressed?plan.standard:plan.fitted;
    }
    void applying(EyeExtent next,const OpticalExtent& plan){
        if(!suppressed&&next==plan.fitted&&next!=plan.standard)fullSize=plan.standard;
        else fullSize.reset();
    }
    std::optional<EyeExtent> recover(){
        auto fallback=fullSize;
        if(fallback){suppressed=true;fullSize.reset();}
        return fallback;
    }
};
} // namespace flvr::preview
