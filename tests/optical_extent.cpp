// SPDX-License-Identifier: GPL-3.0-or-later
#include "optical_extent.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using namespace flvr::preview;
constexpr double pi=3.14159265358979323846;
constexpr double pixelTolerance=.01;
constexpr float standardAspect=15.f/11.f;
struct Totals {
    unsigned cases{},eyeSamples{};
    double maxPixelError{};
};

void require(bool ok,const std::string& context,const char* reason) {
    if(!ok)throw std::runtime_error(context+": "+reason);
}
void compare_pixels(double a,double b,Totals& totals,const std::string& context,const char* reason) {
    const double error=std::abs(a-b);
    if(!(error<pixelTolerance))throw std::runtime_error(context+": "+reason+" error="+std::to_string(error)+" pixels");
    totals.maxPixelError=std::max(totals.maxPixelError,error);
}

HeadsetOptics optics_for(Tangents left,Tangents right,unsigned width,unsigned height,double cant) {
    HeadsetOptics o{};o.rays={left,right};o.recommendedWidth=width;o.recommendedHeight=height;
    for(unsigned e=0;e<2;++e) {
        // Different translations and opposing yaw/pitch give the eyes distinct head-space rays.
        const double yaw=(e?1.:-1.)*cant,pitch=(e?-.31:.27)*cant;
        const double c=std::cos(yaw),s=std::sin(yaw),p=std::cos(pitch),t=std::sin(pitch);
        auto& m=o.eyeToHead[e].m;
        m[0][0]=float(c); m[0][1]=float(s*t); m[0][2]=float(s*p); m[0][3]=e?.033f:-.031f;
        m[1][0]=0.f;      m[1][1]=float(p);   m[1][2]=float(-t);  m[1][3]=e?.001f:-.002f;
        m[2][0]=float(-s);m[2][1]=float(c*t); m[2][2]=float(c*p); m[2][3]=e?-.003f:.001f;
    }
    return o;
}

// Work in continuous pixel-edge coordinates: texel i's center is at i + 0.5.
// A symmetric integer crop translates edges and centers by the same integer.
struct Mapping {
    double x,y,fx,fy;
    std::array<double,3> ray;
};
Mapping map_sample(const CameraProfile& p,EyeExtent size,unsigned eye,double u,double v) {
    const auto& b=p.bounds[eye];
    const double x=(double(b.uMin)+u*(double(b.uMax)-b.uMin))*size.width;
    const double y=(double(b.vMin)+v*(double(b.vMax)-b.vMin))*size.height;
    const double tangent=std::tan(double(p.verticalFovDegrees)*pi/360.);
    const double fx=size.width/(2.*tangent*p.sourceAspect),fy=size.height/(2.*tangent);
    return {x,y,fx,fy,{(x-size.width*.5)/fx,(size.height*.5-y)/fy,-1.}};
}

OpticalExtent check(const char* name,const HeadsetOptics& o,uint64_t budget,Totals& totals) {
    const std::string context=std::string(name)+" "+std::to_string(o.recommendedWidth)+"x"+
        std::to_string(o.recommendedHeight)+" budget="+std::to_string(budget);
    CameraProfile original{},fitted{};
    require(make_profile(o,standardAspect,standardAspect,original),context,"invalid test optics");
    const auto out=optical_extent(o,budget);
    const EyeExtent a=out.standard,b=out.fitted;
    require(a==recommended_extent(original.recommendedSourceWidth,original.recommendedSourceHeight,budget),
            context,"standard differs from the existing recommendation");
    require(b.width>=balanced.width&&b.height>=balanced.height&&b.width<=a.width&&b.height<=a.height,
            context,"fitted outside standard or balanced bounds");
    require(b.width%4==0&&b.height%4==0&&b.pixels()<=std::clamp<uint64_t>(budget,balanced.pixels(),maxEyePixels),
            context,"fitted dimensions violate alignment or budget");
    const unsigned cutX=(a.width-b.width)/2,cutY=(a.height-b.height)/2;
    require(2*cutX==a.width-b.width&&2*cutY==a.height-b.height,context,"fractional edge crop");
    const float aspect=float(b.width)/float(b.height);
    require(make_profile(o,aspect,aspect,fitted),context,"fitted aspect cannot produce a projection");

    for(unsigned e=0;e<2;++e) {
        const auto& bounds=original.bounds[e];
        if(cutX)require(double(bounds.uMin)*a.width-cutX>=8.-pixelTolerance&&
                        (1.-bounds.uMax)*a.width-cutX>=8.-pixelTolerance,
                        context,"horizontal crop removed the eight-pixel guard");
        if(cutY)require(double(bounds.vMin)*a.height-cutY>=8.-pixelTolerance&&
                        (1.-bounds.vMax)*a.height-cutY>=8.-pixelTolerance,
                        context,"vertical crop removed the eight-pixel guard");
        const auto& t=o.rays[e];
        // Include exact frustum edges, first and last panel texel centers, and interior samples.
        const std::array<double,8> us{0.,.5/o.recommendedWidth,.073,.25,.5,.83,1.-.5/o.recommendedWidth,1.};
        const std::array<double,8> vs{0.,.5/o.recommendedHeight,.14,.37,.5,.91,1.-.5/o.recommendedHeight,1.};
        for(double v:vs)for(double u:us) {
            const auto before=map_sample(original,a,e,u,v),after=map_sample(fitted,b,e,u,v);
            compare_pixels(after.x+cutX,before.x,totals,context,"source U did not translate by the crop");
            compare_pixels(after.y+cutY,before.y,totals,context,"source V did not translate by the crop");
            const std::array<double,3> wanted{
                double(t.left)+u*(double(t.right)-t.left),-(double(t.top)+v*(double(t.bottom)-t.top)),-1.};
            // Recover each camera-space ray directly from its cropped texel coordinates.
            compare_pixels((after.ray[0]-wanted[0])*before.fx,0.,totals,context,"horizontal ray drift");
            compare_pixels((after.ray[1]-wanted[1])*before.fy,0.,totals,context,"vertical ray drift");
            for(unsigned axis=0;axis<3;++axis) {
                double headWanted=o.eyeToHead[e].m[axis][3];
                double headFitted=fitted.eyeToHead[e].m[axis][3];
                for(unsigned i=0;i<3;++i){
                    headWanted+=o.eyeToHead[e].m[axis][i]*wanted[i];
                    headFitted+=fitted.eyeToHead[e].m[axis][i]*after.ray[i];
                }
                compare_pixels((headWanted-headFitted)*std::max(before.fx,before.fy),0.,
                               totals,context,"head-space ray drift");
            }
            ++totals.eyeSamples;
        }
    }
    ++totals.cases;
    return out;
}

void invalid_inputs(const HeadsetOptics& valid) {
    auto reject=[](const HeadsetOptics& o) {
        const auto result=optical_extent(o,maxEyePixels);
        require(result.standard==EyeExtent{0,0}&&result.fitted==EyeExtent{0,0},"invalid optics","expected zero extents");
    };
    auto o=valid;o.recommendedWidth=0;reject(o);
    o=valid;o.recommendedHeight=0;reject(o);
    o=valid;o.rays[0].right=o.rays[0].left;reject(o);
    o=valid;o.rays[1].bottom=o.rays[1].top-.1f;reject(o);
    o=valid;o.rays[1].top=std::numeric_limits<float>::quiet_NaN();reject(o);
    o=valid;o.rays[0].left=-std::numeric_limits<float>::infinity();reject(o);
    for(float extent:{.0001f,1000000.f}) {
        o=valid;o.rays.fill(Tangents{-extent,extent,-extent,extent});reject(o);
    }
}
}

int main()try {
    Totals totals;
    const Tangents unit{-1,1,-1,1};
    const auto null=optics_for(unit,unit,980,1100,0.);
    const auto known=check("Null",null,maxEyePixels,totals);
    require(known.standard==EyeExtent{1500,1100}&&known.fitted==EyeExtent{1116,1100},
            "Null","expected 192 integer pixels to be removed from each side");
    const auto floor=check("zero budget",null,0,totals);
    require(floor.standard==balanced&&floor.fitted==balanced,"zero budget","balanced must be preserved");

    const Tangents wide{-standardAspect,standardAspect,-.60f,.60f};
    const auto vertical=check("vertical border",optics_for(wide,wide,1500,800,.20),maxEyePixels,totals);
    require(vertical.fitted.width==vertical.standard.width&&vertical.fitted.height<vertical.standard.height,
            "vertical border","expected top/bottom crop");
    const auto unionEdges=optics_for({-standardAspect,.27f,-1.f,.48f},{-.45f,standardAspect,-.43f,1.f},1320,1380,.31);
    const auto full=check("union of both eyes",unionEdges,maxEyePixels,totals);
    require(full.fitted==full.standard,"union of both eyes","each eye protects a different outer edge");

    struct Case {const char* name;Tangents left,right;double cant;};
    const std::array<Case,7> modes{{
        {"symmetric",unit,unit,0.},
        {"canted asymmetric",{-.82f,.74f,-1.23f,.91f},{-.65f,.93f,-.87f,1.19f},.29},
        {"horizontal limit",{-1.85f,.94f,-.71f,.69f},{-.86f,1.92f,-.81f,.56f},.36},
        {"one eye limits both",{-1.60f,1.74f,-1.10f,.76f},{-.39f,.54f,-.62f,.43f},.12},
        {"crossed limits",{-1.40f,.70f,-.42f,.58f},{-.21f,1.37f,-1.18f,.85f},.24},
        {"near fit",{-1.35f,1.34f,-.98f,.95f},{-1.32f,1.33f,-1.f,.93f},0.},
        {"off-centre",{.08f,1.38f,-.54f,.75f},{-1.49f,-.11f,-.8f,.36f},.19}
    }};
    const std::array<EyeExtent,6> sizes{{{1,1},{853,1079},{980,1100},{1521,913},{1600,1890},{8192,8192}}};
    const std::array<uint64_t,8> budgets{0,balanced.pixels()-1,balanced.pixels(),900000,1650000,3600000,maxEyePixels,UINT64_MAX};
    for(const auto& c:modes)for(auto size:sizes)for(auto budget:budgets)
        check(c.name,optics_for(c.left,c.right,size.width,size.height,c.cant),budget,totals);
    invalid_inputs(null);
    require(known.meter_inset(known.standard)==std::array<uint32_t,2>{192,0}&&
            known.meter_inset(known.fitted)==std::array<uint32_t,2>{0,0}&&
            known.meter_inset(balanced)==std::array<uint32_t,2>{0,0},"meter","invalid field translation");
    require(vertical.meter_inset(vertical.standard)[1]==(vertical.standard.height-vertical.fitted.height)/2,
            "meter","vertical inset missing");
    FitSelection fit;
    DensitySelection density;
    density.set_mode(true);
    require(!density.next(fit.choose(known),1),"selection","size changed before settling");
    auto choice=density.next(fit.choose(known),751);
    require(choice&&*choice==known.fitted,"selection","fit not selected");
    fit.applying(*choice,known);density.apply(*choice);
    require(!density.next(fit.choose(known),1650),"selection","fit oscillated");
    auto restored=fit.recover();
    require(restored&&*restored==known.standard,"recovery","did not restore optical density");
    density.apply(*restored);
    require(!density.next(fit.choose(known),3300)&&!fit.recover(),"recovery","retried rejected fit");
    density.reject();
    require(!density.next(fit.choose(known),4200)&&density.current==balanced,"recovery","balanced fallback");
    density.set_mode(false);fit.reset();density.set_mode(true);
    require(fit.choose(known)==known.fitted&&!fit.fullSize,"reset","mode change did not clear rejection");
    fit.applying(full.standard,full);
    require(!fit.recover(),"uncropped","unexpected fallback to itself");
    std::printf("%u geometry cases, %u eye samples, maximum error %.6f pixels.\n",totals.cases,totals.eyeSamples,totals.maxPixelError);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
