// SPDX-License-Identifier: GPL-3.0-or-later
#include "headset_projection.hpp"
#include <cstdio>
#include <stdexcept>
using namespace flvr::preview;
void require(bool ok,const char* s){if(!ok)throw std::runtime_error(s);}
vr::HmdMatrix44_t projection(Tangents t){
    vr::HmdMatrix44_t m{};m.m[0][0]=2.f/(t.right-t.left);m.m[0][2]=(t.right+t.left)/(t.right-t.left);
    m.m[1][1]=2.f/(t.bottom-t.top);m.m[1][2]=-(t.bottom+t.top)/(t.bottom-t.top);m.m[3][2]=-1;return m;
}
int main(){
 try{
    HeadsetOptics optics;optics.recommendedWidth=980;optics.recommendedHeight=1100;
    optics.rays={Tangents{-1.17f,.76f,-.87f,1.09f},Tangents{-.79f,1.26f,-.94f,1.08f}};
    for(unsigned i=0;i<2;++i){
        float a=(i?1.f:-1.f)*.17f;auto& m=optics.eyeToHead[i].m;
        m[0][0]=m[2][2]=std::cos(a);m[1][1]=1;m[0][2]=std::sin(a);m[2][0]=-std::sin(a);m[0][3]=(i?.033f:-.033f);
    }
    unsigned rays{};for(auto aspect:{.7f,960.f/704.f,16.f/9.f}){
        CameraProfile p;require(make_profile(optics,aspect,aspect,p),"make asymmetric projection");
        const double ty=std::tan(p.verticalFovDegrees*3.141592653589793/360.);
        for(unsigned i=0;i<2;++i){
            auto t=optics.rays[i];Tangents canonical;auto matrix=projection(t);
            require(canonical_rays(matrix,t,canonical),"raw and clip projection reject matching data");
            t.left+=.02f;require(!canonical_rays(matrix,t,canonical),"accepted invalid raw frustum");t=optics.rays[i];
            auto b=p.bounds[i];require((b.uMax-b.uMin)*p.recommendedSourceWidth+0.1f>=optics.recommendedWidth&&
                (b.vMax-b.vMin)*p.recommendedSourceHeight+.1f>=optics.recommendedHeight,"undersized suggested source");
            for(unsigned y=0;y<=8;++y)for(unsigned x=0;x<=8;++x){
                float u=x/8.f,v=y/8.f;
                const double su=b.uMin+u*(b.uMax-b.uMin),sv=b.vMin+v*(b.vMax-b.vMin);
                const double expected[3]{t.left+u*(t.right-t.left),-(t.top+v*(t.bottom-t.top)),-1};
                const double actual[3]{(2.*su-1)*ty*aspect,(1.-2.*sv)*ty,-1};
                for(unsigned axis=0;axis<3;++axis){double e=optics.eyeToHead[i].m[axis][3],got=p.eyeToHead[i].m[axis][3];
                    for(unsigned k=0;k<3;++k){e+=optics.eyeToHead[i].m[axis][k]*expected[k];got+=p.eyeToHead[i].m[axis][k]*actual[k];}
                    require(std::abs(e-got)<1.e-5,"wrong eye ray, origin, optical center or top/bottom");}
                ++rays;
            }
        }
    }
    CameraProfile p;for(auto& t:optics.rays)t={-1,1,-1,1};require(make_profile(optics,960.f/704.f,960.f/704.f,p),"Null profile");
    require(std::abs(p.verticalFovDegrees-90.f)<.001f&&std::abs(p.bounds[0].uMin-.1333333f)<.0001f&&p.bounds[0].vMin<.0001f,"Null analytic frustum");
    require(matches_projection(p,90.f,1500.f/1100.f,false),"matching headset eye rejected");
    require(matches_projection(p,90.f,960.f/704.f,false),"matching balanced eye rejected");
    require(!matches_projection(p,90.f,1.5f,false),"3:2 camera admitted for 15:11 profile");
    require(!matches_projection(p,90.f,p.sourceAspect,true),"dynamic aspect cannot guarantee eye rays");
    require(!matches_projection(p,89.f,p.sourceAspect,false),"wrong vertical FOV accepted");
    require(!matches_projection(p,90.f,NAN,false)&&!matches_projection(p,NAN,p.sourceAspect,false),"nonfinite projection");
    CameraProfile nonSquare;
    require(make_profile(optics,15.f/11.f,1.5f,nonSquare) &&
            matches_projection(nonSquare,90.f,1.5f,false) &&
            !matches_projection(nonSquare,90.f,15.f/11.f,false),"camera and raster aspect conflated");
    require(!make_profile(optics,NAN,1,p),"invalid source aspect accepted");
    std::printf("%u asymmetric, canted, multi-aspect ray samples matched within 1e-5, Null 90 degree VFOV with bounds %.6f..%.6f. Suggested source %u x %u.\n",rays,p.bounds[0].uMin,p.bounds[0].uMax,p.recommendedSourceWidth,p.recommendedSourceHeight);return 0;
 } catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
