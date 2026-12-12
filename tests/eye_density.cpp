// SPDX-License-Identifier: GPL-3.0-or-later
#include "eye_density.hpp"
#include "headset_projection.hpp"
#include <cstdio>
#include <stdexcept>
using namespace flvr::preview;
void require(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
int main() try {
    HeadsetOptics null;
    null.recommendedWidth=980;null.recommendedHeight=1100;
    null.rays={Tangents{-1,1,-1,1},Tangents{-1,1,-1,1}};
    CameraProfile profile;
    require(make_profile(null,15.f/11,15.f/11,profile),"optical profile");
    const auto large=recommended_extent(profile.recommendedSourceWidth,profile.recommendedSourceHeight,maxEyePixels);
    require(large==EyeExtent{1500,1100},"Null recommended scale");
    for(auto uv:profile.bounds)
        require((uv.uMax-uv.uMin)*large.width+.01f>=null.recommendedWidth && (uv.vMax-uv.vMin)*large.height+.01f>=null.recommendedHeight,
                "cropped density too low");
    require(eye_pixel_budget(0,UINT64_MAX)==balanced.pixels(),"over-budget clamp");
    require(eye_pixel_budget(4ull<<30,(4ull<<30)-(256ull<<20))==balanced.pixels(),"reserve");
    require(eye_pixel_budget(UINT64_MAX,0)==maxEyePixels,"upper clamp");
    for(auto n:{0u,1u,599u,960u,1501u,8192u,UINT32_MAX})
        for(auto cap:{0ull,900000ull,1650000ull,4000000ull,UINT64_MAX}){
            auto extent=recommended_extent(n,n,cap);
            require(extent.pixels()<=std::clamp<uint64_t>(cap,balanced.pixels(),maxEyePixels),"budget");
            require(extent.width%4==0 && extent.height%4==0 && extent.width*11==extent.height*15,"shape");
        }
    DensitySelection state;
    require(!state.next(large,0),"default balanced");
    state.set_mode(true);
    require(!state.next(large,100) && !state.next(large,849),"dwell");
    const EyeExtent other{1800,1320};
    require(!state.next(other,850) && !state.next(large,851),"jitter");
    require(state.next(large,1601)==large,"stable target");
    state.apply(large);require(!state.next(large,1700),"repeat rebuild");
    state.reject();require(!state.next(large,10000)&&!state.next(large,20000),"allocation retry loop");
    state.set_mode(false);state.set_mode(true);
    require(!state.next(large,20100)&&state.next(large,20850)==large,"explicit retry");
    state.apply(large);state.set_mode(false);require(state.next(large,21000)==balanced,"immediate return to balanced");
    std::printf("Null crop %.4f..%.4f, %ux%u raw, allocation caps and stable rebuild transitions verified.\n",profile.bounds[0].uMin,profile.bounds[0].uMax,large.width,large.height);
    return 0;
} catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
