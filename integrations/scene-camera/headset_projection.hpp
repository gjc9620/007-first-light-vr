// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <openvr.h>
#include "tracked_head.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace flvr::preview {
// Tangents use image coordinates: +x right and +y down.
struct Tangents {float left{},right{},top{},bottom{};};
struct HeadsetOptics {
    std::array<Tangents,2> rays{};
    std::array<vr::HmdMatrix34_t,2> eyeToHead{};
    uint32_t recommendedWidth{},recommendedHeight{};
};
struct CameraProfile {
    HeadSample head{};
    uint64_t token{};
    float verticalFovDegrees{},sourceAspect{},rasterAspect{};
    std::array<vr::HmdMatrix34_t,2> eyeToHead{};
    std::array<vr::VRTextureBounds_t,2> bounds{};
    uint32_t recommendedSourceWidth{},recommendedSourceHeight{};
    uint64_t availableEyePixels{};
};
// Camera rays use sourceAspect. Texture dimensions alone cannot establish
// that the game used that projection for either eye.
inline bool matches_projection(const CameraProfile& profile, float fov, float aspect, bool automatic) {
    return !automatic && std::isfinite(aspect) && aspect > 0.f &&
           std::abs(aspect - profile.sourceAspect) <= 1.e-5f &&
           std::isfinite(fov) && std::abs(fov - profile.verticalFovDegrees) <= .001f;
}
inline bool canonical_rays(const vr::HmdMatrix44_t& p,Tangents raw,Tangents& out){
    const auto close=[](float a,float b){return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=.001f*std::max({1.f,std::abs(a),std::abs(b)});};
    if(!(p.m[0][0]>0.f&&p.m[1][1]>0.f)||!close(p.m[3][2],-1.f))return false;
    // Project a camera-space ray (x, y, -1) to NDC, then solve for each edge.
    out={(-1.f+p.m[0][2])/p.m[0][0],(1.f+p.m[0][2])/p.m[0][0],
         -(1.f+p.m[1][2])/p.m[1][1],-(-1.f+p.m[1][2])/p.m[1][1]};
    const bool normal=close(raw.top,out.top)&&close(raw.bottom,out.bottom);
    const bool oppositeY=close(-raw.bottom,out.top)&&close(-raw.top,out.bottom);
    return close(raw.left,out.left)&&close(raw.right,out.right)&&(normal||oppositeY)&&
           out.left<out.right&&out.top<out.bottom;
}
inline bool read_optics(vr::IVRSystem& system,HeadsetOptics& out){
    system.GetRecommendedRenderTargetSize(&out.recommendedWidth,&out.recommendedHeight);
    if(!out.recommendedWidth||!out.recommendedHeight)return false;
    for(unsigned i=0;i<2;++i){
        auto eye=static_cast<vr::EVREye>(i);Tangents raw{};
        system.GetProjectionRaw(eye,&raw.left,&raw.right,&raw.top,&raw.bottom);
        if(!canonical_rays(system.GetProjectionMatrix(eye,.1f,100.f),raw,out.rays[i]))return false;
        out.eyeToHead[i]=system.GetEyeToHeadTransform(eye);
        const auto& r=out.eyeToHead[i].m;
        for(unsigned a=0;a<3;++a){
            if(!std::isfinite(r[a][3]))return false;
            for(unsigned b=0;b<3;++b){
                const float dot=r[0][a]*r[0][b]+r[1][a]*r[1][b]+r[2][a]*r[2][b];
                if(!std::isfinite(dot)||std::abs(dot-(a==b?1.f:0.f))>.005f)return false;
            }
        }
        const float det=r[0][0]*(r[1][1]*r[2][2]-r[1][2]*r[2][1])
                       -r[0][1]*(r[1][0]*r[2][2]-r[1][2]*r[2][0])
                       +r[0][2]*(r[1][0]*r[2][1]-r[1][1]*r[2][0]);
        if(!std::isfinite(det)||std::abs(det-1.f)>.01f)return false;
    }
    return out.eyeToHead[0].m[0][3]<out.eyeToHead[1].m[0][3];
}
inline bool make_profile(const HeadsetOptics& o,float rasterAspect,float cameraAspect,CameraProfile& result){
    if(!std::isfinite(rasterAspect)||!std::isfinite(cameraAspect)||rasterAspect<=0||cameraAspect<=0||
       !o.recommendedWidth||!o.recommendedHeight)return false;
    float ty{};
    for(const auto& t:o.rays){
        for(float e:{t.left,t.right,t.top,t.bottom})if(!std::isfinite(e))return false;
        if(t.left>=t.right||t.top>=t.bottom)return false;
        ty=std::max({ty,std::abs(t.left)/cameraAspect,std::abs(t.right)/cameraAspect,std::abs(t.top),std::abs(t.bottom)});
    }
    const float fov=2.f*std::atan(ty)*57.29577951308232f;
    if(!std::isfinite(fov)||fov<1||fov>=179)return false;
    const float tx=ty*cameraAspect;
    CameraProfile p{};p.sourceAspect=cameraAspect;p.rasterAspect=rasterAspect;p.verticalFovDegrees=fov;p.eyeToHead=o.eyeToHead;
    float height{};
    for(unsigned i=0;i<2;++i){
        const auto& t=o.rays[i];auto& b=p.bounds[i];
        const auto uv=[](float t,float center){return std::clamp(.5f+.5f*t/center,0.f,1.f);};
        b={uv(t.left,tx),uv(t.top,ty),uv(t.right,tx),uv(t.bottom,ty)};
        if(b.uMin>=b.uMax||b.vMin>=b.vMax)return false;
        height=std::max({height,o.recommendedWidth/((b.uMax-b.uMin)*rasterAspect),o.recommendedHeight/(b.vMax-b.vMin)});
    }
    if(!std::isfinite(height))return false;
    height=std::min({height,16384.f,16384.f/rasterAspect});
    p.recommendedSourceHeight=static_cast<uint32_t>(std::ceil(height));
    p.recommendedSourceWidth=static_cast<uint32_t>(std::ceil(height*rasterAspect));result=p;return true;
}
inline bool same_optics(const HeadsetOptics& a,const HeadsetOptics& b){
    if(a.recommendedWidth!=b.recommendedWidth||a.recommendedHeight!=b.recommendedHeight)return false;
    const auto closeValue=[](float x,float y){return std::abs(x-y)<1.e-5f;};
    for(unsigned e=0;e<2;++e){
        const auto& x=a.rays[e];const auto& y=b.rays[e];
        if(!closeValue(x.left,y.left)||!closeValue(x.right,y.right)||!closeValue(x.top,y.top)||!closeValue(x.bottom,y.bottom))return false;
        for(unsigned r=0;r<3;++r)for(unsigned c=0;c<4;++c)if(!closeValue(a.eyeToHead[e].m[r][c],b.eyeToHead[e].m[r][c]))return false;
    }
    return true;
}
}
