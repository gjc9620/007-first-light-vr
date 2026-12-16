// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "eye_density.hpp"
#include <cmath>

namespace flvr::preview {
// A per-eye OpenXR raster. Optics and IPD are always taken from the runtime.
// Apply the multiplier before allocating the XR swapchains. Their effective
// dimensions then drive the two game cameras through oxr::extent.
struct RenderResolution {
    EyeExtent base{};
    double scale{1.0};
    static RenderResolution settings(int64_t width,int64_t height,double multiplier) noexcept {
        RenderResolution result;
        if(width>=640&&width<=16384&&height>=640&&height<=16384)
            result.base={uint32_t(width),uint32_t(height)};
        if(std::isfinite(multiplier)&&multiplier>=.25&&multiplier<=1.50)
            result.scale=multiplier;
        return result;
    }
    EyeExtent target(EyeExtent recommended,EyeExtent maximum) const noexcept {
        if(!maximum.width||!maximum.height||!recommended.width||!recommended.height)return {};
        if(!base.width&&scale==1.&&recommended.width<=maximum.width&&recommended.height<=maximum.height)
            return recommended;
        const auto input=base.width?base:recommended;
        const auto capW=std::min(maximum.width,8192u),capH=std::min(maximum.height,8192u);
        // Reduce both axes together at the runtime limit. The menu and
        // stereo renderer continue to share one pair of swapchains.
        const double factor=std::min({scale,double(capW)/input.width,double(capH)/input.height,
                                      std::sqrt(40000000./input.pixels())});
        const auto side=[&](uint32_t value,uint32_t cap){
            return std::min(cap,std::max(320u,uint32_t(std::lround(value*factor))));
        };
        auto w=side(input.width,capW),h=side(input.height,capH);
        if(uint64_t(w)*h>40000000u)h=40000000u/w;
        return {w,h};
    }
};
} // namespace flvr::preview
