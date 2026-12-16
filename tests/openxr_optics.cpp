// SPDX-License-Identifier: GPL-3.0-or-later
#include "openxr/optics.hpp"
#include "render_resolution.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace flvr;
using preview::EyeExtent;
constexpr uint64_t panelPixels=3840ull*3552;
using Views=std::array<XrView,2>;

void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
void near(double got,double wanted,double epsilon,const char* message) {
    if(!(std::abs(got-wanted)<=epsilon)){
        std::cerr<<message<<" expected "<<wanted<<" observed "<<got<<'\n';
        throw std::runtime_error(message);
    }
}
XrFovf frustum(float left,float right,float up,float down) {
    return {std::atan(left),std::atan(right),std::atan(up),std::atan(down)};
}
Views standard(unsigned w=3840,unsigned h=3552) {
    Views views{};
    const float aspect=float(w)/h;
    for(unsigned i=0;i<2;i++) {
        views[i].type=XR_TYPE_VIEW;
        views[i].pose.orientation.w=1;
        views[i].pose.position.x=i?.032f:-.032f;
        views[i].fov=frustum(-aspect,aspect,1,-1);
    }
    return views;
}
preview::HeadsetOptics read(const Views& v,unsigned w,unsigned h) {
    preview::HeadsetOptics o{};
    require(oxr::headset(v.data(),w,h,o),"Valid XR stereo views rejected");
    return o;
}
void bounds(const preview::HeadsetOptics& o,EyeExtent size,bool fullDensity) {
    preview::CameraProfile p{};
    const float aspect=float(size.width)/size.height;
    require(preview::make_profile(o,aspect,aspect,p),"Profile cannot express valid XR frustum");
    const double halfY=std::tan(p.verticalFovDegrees*std::acos(-1.)/360.);
    const double halfX=halfY*aspect;
    for(unsigned i=0;i<2;i++) {
        auto b=p.bounds[i];const auto r=o.rays[i];
        require(b.uMin>=0&&b.uMin<b.uMax&&b.uMax<=1&&b.vMin>=0&&b.vMin<b.vMax&&b.vMax<=1,"Invalid normalized crop");
        near((2.*b.uMin-1)*halfX,r.left,2e-6,"Wrong left crop ray");
        near((2.*b.uMax-1)*halfX,r.right,2e-6,"Wrong right crop ray");
        near((2.*b.vMin-1)*halfY,r.top,2e-6,"Wrong top crop ray");
        near((2.*b.vMax-1)*halfY,r.bottom,2e-6,"Wrong bottom crop ray");
        if(fullDensity) {
            require((double(b.uMax)-b.uMin)*size.width+.002>=o.recommendedWidth,"Visible recommended columns were lost");
            require((double(b.vMax)-b.vMin)*size.height+.002>=o.recommendedHeight,"Visible recommended rows were lost");
        }
    }
}
void density() {
    const auto o=read(standard(),3840,3552);
    for(auto cap:{panelPixels, panelPixels+1, oxr::maxPixels,UINT64_MAX}) {
        auto result=oxr::extent(o,cap);
        require(result==EyeExtent{3840,3552},"3840x3552 panel changed at native budget");
        bounds(o,result,true);
    }
    require(oxr::extent(o,panelPixels-1)==EyeExtent{3836,3552},"One-pixel budget shortfall should reduce only the limiting four columns");
    const auto odd=read(standard(3839,3551),3839,3551);
    auto aligned=oxr::extent(odd,oxr::maxPixels);
    require(aligned==EyeExtent{3840,3552},"Odd recommendations must round up independently");
    bounds(odd,aligned,true);
    const auto tall=read(standard(480,1600),480,1600);
    auto portrait=oxr::extent(tall,oxr::maxPixels);
    require(portrait==EyeExtent{640,1600},"Minimum source width must preserve portrait panel height");
    bounds(tall,portrait,true);
    const auto clipped=read(standard(16000,16000),16000,16000);
    const auto hires=oxr::extent(clipped,UINT64_MAX);
    require(hires.pixels()<=oxr::maxPixels&&hires.width<=6144&&hires.height<=6144,"Area/axis safety caps exceeded");
    bounds(clipped,hires,false);
    const auto wide=read(standard(8192,1024),8192,1024);
    require(oxr::extent(wide,oxr::maxPixels)==EyeExtent{6144,768},"6144-axis cap scaled short axis incorrectly");
    for(uint64_t cap:{preview::balanced.pixels(),1000000ull,2000000ull,panelPixels-1}) {
        const auto e=oxr::extent(o,cap);
        require(e.width%4==0&&e.height%4==0&&e.pixels()<=cap&&e.width>=640&&e.height>=640,"Clamped extent violates budget/alignment");
        bounds(o,e,false);
    }
    require(oxr::extent(o,0)==EyeExtent{}&&oxr::extent(o,preview::balanced.pixels()-1)==EyeExtent{},"Insufficient budget exceeded");
    constexpr uint64_t reserve=1ull<<30, used=5ull<<30;
    require(oxr::pixel_budget(used+reserve+192*panelPixels,used)==panelPixels,"Incorrect memory/density units");
    require(oxr::pixel_budget(0,UINT64_MAX)==preview::balanced.pixels(),"Budget subtraction underflow");
    require(oxr::pixel_budget(UINT64_MAX,0)==oxr::maxPixels,"Budget clamp overflow");
}
void canted() {
    auto views=standard();
    views[0].fov=frustum(-1.2f,.8f,1.05f,-.85f);
    views[1].fov=frustum(-.9f,1.25f,.92f,-1.1f);
    const double k=std::sqrt(14.);
    for(unsigned i=0;i<2;i++) {
        const double angle=i?.18:-.23,s=std::sin(angle/2);
        const float rounding=i?1.0002f:1.f;
        views[i].pose.orientation={float(s/k)*rounding,float(3*s/k)*rounding,float(-2*s/k)*rounding,float(std::cos(angle/2))*rounding};
        views[i].pose.position={i?.033f:-.031f,i?.002f:-.001f,i?-.004f:.001f};
    }
    auto o=read(views,3840,3552);
    for(unsigned i=0;i<2;i++){
        const auto& m=o.eyeToHead[i].m;const auto p=views[i].pose.position;
        near(m[0][3],p.x,1e-8,"Wrong per-eye X");near(m[1][3],p.y,1e-8,"Wrong per-eye Y");near(m[2][3],p.z,1e-8,"Wrong per-eye Z");
        // Independently rotate a ray using Rodrigues' formula about (1,3,-2).
        const std::array<double,3> axis{1/k,3/k,-2/k}, ray{.31,-.27,-1};
        const std::array<double,3> cross{axis[1]*ray[2]-axis[2]*ray[1],axis[2]*ray[0]-axis[0]*ray[2],axis[0]*ray[1]-axis[1]*ray[0]};
        const double dot=axis[0]*ray[0]+axis[1]*ray[1]+axis[2]*ray[2],a=i?.18:-.23;
        for(unsigned j=0;j<3;j++) {
            const double expected=ray[j]*std::cos(a)+cross[j]*std::sin(a)+axis[j]*dot*(1-std::cos(a));
            near(m[j][0]*ray[0]+m[j][1]*ray[1]+m[j][2]*ray[2],expected,3e-7,"Cant rotation transposed/scaled");
        }
        const auto f=views[i].fov;const auto t=o.rays[i];
        near(t.left,std::tan(f.angleLeft),1e-7,"Wrong horizontal sign");
        near(t.top,-std::tan(f.angleUp),1e-7,"Wrong vertical sign");
    }
    near(std::hypot(o.eyeToHead[1].m[0][3]-o.eyeToHead[0].m[0][3],o.eyeToHead[1].m[1][3]-o.eyeToHead[0].m[1][3],
                    o.eyeToHead[1].m[2][3]-o.eyeToHead[0].m[2][3]),std::sqrt(.064*.064+.003*.003+.005*.005),1e-7,"Lost eye separation");
    const auto e=oxr::extent(o,oxr::maxPixels);
    bounds(o,e,true);
    preview::CameraProfile p{};
    require(preview::make_profile(o,float(e.width)/e.height,float(e.width)/e.height,p),"Asymmetric projection failed");
    require(p.bounds[0].uMin!=p.bounds[1].uMin&&p.bounds[0].vMin!=p.bounds[1].vMin,"Different XR optical centers collapsed");
}
void invalid() {
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    const auto good=standard();preview::HeadsetOptics saved=read(good,3840,3552),out=saved;
    auto reject=[&](auto mutate){
        Views bad=good;mutate(bad[1]);
        require(!oxr::headset(bad.data(),3840,3552,out)&&preview::same_optics(saved,out),"Invalid view changed accepted optics");
    };
    reject([](XrView& v){v.type=XR_TYPE_UNKNOWN;});
    reject([&](XrView& v){v.fov.angleUp=nan;});
    reject([&](XrView& v){v.fov.angleRight=inf;});
    reject([](XrView& v){v.fov.angleLeft=v.fov.angleRight;});
    reject([](XrView& v){v.fov.angleDown=1.58f;});
    reject([&](XrView& v){v.pose.position.z=nan;});
    reject([](XrView& v){v.pose.orientation={0,0,0,.5f};});
    reject([&](XrView& v){v.pose.orientation.x=inf;});
    reject([](XrView& v){v.pose.position.x=-.032f;});
    reject([](XrView& v){v.pose.position.x=.12f;});
    reject([](XrView& v){v.pose.position.x=-.02f;});
    require(!oxr::headset(nullptr,3840,3552,out)&&!oxr::headset(good.data(),0,3552,out)&&!oxr::headset(good.data(),3840,16385,out),"Invalid extent/null views accepted");
    for(bool width:{false,true}){
        auto malformed=saved;(width?malformed.recommendedWidth:malformed.recommendedHeight)=0;
        require(oxr::extent(malformed,oxr::maxPixels)==EyeExtent{},"Zero recommended axis accepted");
        (width?malformed.recommendedWidth:malformed.recommendedHeight)=UINT32_MAX;
        require(oxr::extent(malformed,oxr::maxPixels)==EyeExtent{},"Oversized recommended axis accepted");
    }
    auto bad=saved;bad.rays[0].left=-inf;require(oxr::extent(bad,oxr::maxPixels)==EyeExtent{},"Infinite ray accepted");
    bad=saved;bad.rays[1].bottom=nan;require(oxr::extent(bad,oxr::maxPixels)==EyeExtent{},"NaN ray accepted");
    bad=saved;bad.rays[1].top=bad.rays[1].bottom;require(oxr::extent(bad,oxr::maxPixels)==EyeExtent{},"Empty frustum accepted");
}
}
static void renderTargets(){
    using R=flvr::preview::RenderResolution;
    const EyeExtent full{6256,5024},limit{8192,8192};
    require(R{}.target(full,limit)==full,"Default changed the runtime recommendation");
    require(R::settings(0,0,.5).target(full,limit)==EyeExtent{3128,2512},"Multiplier is not per axis");
    require(R::settings(3200,3200,.75).target(full,limit)==EyeExtent{2400,2400},"Base and scale");
    require(R::settings(2560,2560,1.5).target(full,limit)==EyeExtent{3840,3840},"Supersample");
    require(R::settings(3000,2000,1.5).target(full,{3900,4500})==EyeExtent{3900,2600},"Aspect at cap");
    require(R::settings(640,640,.25).target(full,limit)==EyeExtent{320,320},"Floor");
    require(R::settings(-1,3200,NAN).target(full,limit)==full,"Invalid settings");
    require(R::settings(16384,16384,1.5).target(full,limit).pixels()<=40000000,"Eye budget");
    require(R::settings(0,0,.5).target({1919,1729},limit)==EyeExtent{960,865},"Odd eye rounding");
}
static void movingHead(){
    using namespace flvr::preview;
    HeadTracker h;
    constexpr float s=.70710678f;
    const RigidPose seated{0,s,0,s, .3f,1.25f,-.4f};
    require(!h.update({},false,false).valid(),"Menu calibrated the head before gameplay");
    auto initial=h.update(seated,true,false);
    const auto near=[](float x,float y){return std::abs(x-y)<.00001f;};
    require(initial.valid()&&near(initial.relative.w,1)&&near(initial.relative.tx,0)&&
        near(initial.relative.ty,0)&&near(initial.relative.tz,0),"Initial pose did not become neutral");
    RigidPose move{0,0,s,s,.1f,.2f,-.3f};
    const auto shifted=seated*move;
    auto b=h.update(shifted,true,false);
    float eye[3][4]={{1,0,0,-.0352f},{0,1,0,0},{0,0,1,0}};
    b.relative.apply(eye);
    require(b.sample>initial.sample&&near(eye[0][0],0)&&near(eye[1][0],1)&&
        near(eye[0][3],.1f)&&near(eye[1][3],.1648f)&&near(eye[2][3],-.3f),"Head motion or rotated IPD was lost");
    require(!h.update({0,0,0,0},true,true).valid(),"Invalid pose accepted for recenter");
    auto r=h.update(shifted,true,true);
    require(r.origin!=initial.origin&&near(r.relative.w,1)&&near(r.relative.tx,0)&&
        near(r.relative.ty,0)&&near(r.relative.tz,0)&&near(r.world.tx,shifted.tx),"Recenter changed physical pose");
    auto after=h.update(shifted*RigidPose{s,0,0,s,.05f,0,0},true,false);
    require(near(after.relative.x,s)&&near(after.relative.tx,.05f)&&
        near(after.relative.ty,0)&&near(after.relative.tz,0),"Pitch or translation after recenter");
    h.reset();
    require(!h.update({},false,false).valid(),"Stale pose after reset");
    require(h.update({},true,false).origin!=r.origin,"Reset did not invalidate old reference space");
}
int main() {
    try {
        density();canted();invalid();movingHead();renderTargets();
        std::cout<<"OpenXR native 3840x3552, independent rounding under caps, canted IPD and UV rays, and invalid input checks passed.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
