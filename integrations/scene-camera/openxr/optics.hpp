// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../optical_extent.hpp"
#include <openxr/openxr.h>

namespace flvr::oxr {
// OpenXR reports view poses in the VIEW space. The game cameras remain
// attached to the player's camera. Do not bake a second head pose into them.
inline bool headset(const XrView* views,uint32_t width,uint32_t height,preview::HeadsetOptics& result) {
    if(!views||!width||!height||width>16384||height>16384)return false;
    preview::HeadsetOptics out{};
    out.recommendedWidth=width;out.recommendedHeight=height;
    for(unsigned i=0;i<2;++i){
        const auto& v=views[i];const auto f=v.fov;
        if(v.type!=XR_TYPE_VIEW)return false;
        for(float a:{f.angleLeft,f.angleRight,f.angleUp,f.angleDown})
            if(!std::isfinite(a)||std::abs(a)>=1.5707963f)return false;
        if(f.angleLeft>=f.angleRight||f.angleDown>=f.angleUp)return false;
        out.rays[i]={std::tan(f.angleLeft),std::tan(f.angleRight),-std::tan(f.angleUp),-std::tan(f.angleDown)};
        auto [x,y,z,w]=v.pose.orientation;
        const float len=x*x+y*y+z*z+w*w;
        const auto p=v.pose.position;
        if(!std::isfinite(len)||std::abs(len-1)>.001f||
           !(std::hypot(p.x,p.y,p.z)<.25f))return false;
        // A runtime's unit quaternion is rounded to floats. Preserve a rigid
        // rotation for every accepted pose, including near the norm tolerance.
        const float invLen=1.f/std::sqrt(len);
        x*=invLen;y*=invLen;z*=invLen;w*=invLen;
        out.eyeToHead[i]={{{1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),p.x},
                            {2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),p.y},
                            {2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y),p.z}}};
    }
    const auto a=views[0].pose.position,b=views[1].pose.position;
    const float ipd=std::hypot(b.x-a.x,b.y-a.y,b.z-a.z);
    if(!(b.x>a.x&&ipd>=.035f&&ipd<=.105f))return false;
    result=out;
    return true;
}

// Retail 1.4 with DLAA repeatedly stopped during rig creation at 6048 x
// 4160. Keep camera attachments near the tested 5484 x 3772 envelope.
// The OpenXR output raster and asymmetric eye FOV remain independent.
inline constexpr uint64_t maxPixels=20ull*1024*1024;
inline uint64_t pixel_budget(uint64_t budget,uint64_t used) {
    // Reserve one GiB for other game allocations. Include six FP16 source
    // slots, two engine sources, runtime swapchains and transient targets.
    const auto free=budget-std::min(budget,used);
    const auto spendable=free-std::min<uint64_t>(free,1ull<<30);
    return std::clamp<uint64_t>(spendable/192,preview::balanced.pixels(),maxPixels);
}
inline preview::EyeExtent extent(const preview::HeadsetOptics& o,uint64_t budget) {
    // Fit a shared symmetric frustum to the farthest signed ray on either
    // side. The UV rectangle, not the entire source, needs runtime density.
    if(!o.recommendedWidth||!o.recommendedHeight||o.recommendedWidth>16384||
       o.recommendedHeight>16384||budget<preview::balanced.pixels())return {};
    double tx=0,ty=0,density=0;
    for(const auto& v:o.rays) {
        const double l=v.left,r=v.right,t=v.top,b=v.bottom;
        if(!std::isfinite(l)||!std::isfinite(r)||!std::isfinite(t)||!std::isfinite(b)||!(l<r&&t<b))return {};
        tx=std::max({tx,std::abs(l),std::abs(r)});
        ty=std::max({ty,std::abs(t),std::abs(b)});
        density=std::max({density,o.recommendedWidth/(r-l),o.recommendedHeight/(b-t)});
    }
    double w=2*tx*density,h=2*ty*density;
    if(!std::isfinite(w)||!std::isfinite(h)||w<1||h<1)return {};
    if(w<=preview::balanced.width+.001 && h<=preview::balanced.height+.001)return preview::balanced;
    const double limit=double(std::min(budget,maxPixels));
    constexpr double minSide=640.,maxSide=6144.;
    const auto scale=std::min({1.,maxSide/w,maxSide/h,std::sqrt(limit/(w*h)),
                               limit/(minSide*w),limit/(minSide*h)});
    const auto neighbors=[&](double n){
        const double pixels=std::clamp(n*scale,minSide,maxSide);
        const auto low=uint32_t(std::floor(pixels/4))*4;
        return std::array{low,std::min(low+4,6144u)};
    };
    // Consider rounding each axis independently. Flooring both throws away
    // usable panel rows when just one axis must shrink to stay in budget.
    preview::EyeExtent best{};
    double bestDensity=0;
    for(auto x:neighbors(w))for(auto y:neighbors(h)){
        const preview::EyeExtent candidate{x,y};
        if(candidate.pixels()>limit)continue;
        // Recover the exact recommended extent when float OpenXR angles put
        // the ideal edge less than 1/1000 of a texel past its integer location.
        const double ratio=std::min({1.,(x+.001)/w,(y+.001)/h});
        if(ratio>bestDensity||(ratio==bestDensity&&candidate.pixels()<best.pixels())){
            best=candidate;bestDensity=ratio;
        }
    }
    return best.pixels()?best:preview::balanced;
}
} // namespace flvr::oxr
