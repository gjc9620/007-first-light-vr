// SPDX-License-Identifier: GPL-3.0-or-later
// Regresses the supplied HLSL itself on WARP. All inputs are synthetic.
#include "driver.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs=std::filesystem;
constexpr unsigned w=64,h=48,n=w*h;
constexpr size_t at(unsigned x,unsigned y) {return size_t(y)*w+x;}
using Pixel=std::array<uint16_t,4>; // IEEE binary16 channel bits
using Rgba=std::array<uint8_t,4>;
using Matrix=std::array<float,16>;
using Colors=std::array<Pixel,n>;
struct Parameters {
    uint32_t mainWidth=w,mainHeight=h,eyeWidth=w,eyeHeight=h;
    uint32_t accepted=1,frame=73,left=73,right=73;
    std::array<std::array<float,4>,3> depth{};
    std::array<Matrix,6> transforms{};
    float gain=2.f,strength=.55f;
    uint32_t primary=73,reserved=0;
};
static_assert(offsetof(Parameters,depth)==32 && offsetof(Parameters,transforms)==80);
static_assert(offsetof(Parameters,gain)==464 && sizeof(Parameters)==480 && sizeof(Pixel)==8);
struct Frame {
    Parameters params;
    std::array<Rgba,n> original{};
    std::array<Colors,2> eyes{};
    std::array<std::array<float,n>,3> depths{};
    Frame() {
        for(auto& terms:params.depth) terms[0]=.1f;
        for(auto& m:params.transforms) m[0]=m[5]=m[10]=m[15]=1.f;
        for(auto& d:depths) d.fill(.025f); // Reverse-Z, opaque plane at 4 m.
        for(unsigned y=0;y<h;++y) for(unsigned x=0;x<w;++x) {
            auto i=at(x,y);
            const auto gray=uint8_t(43+x); // Neutral, dim, with known horizontal detail.
            original[i]={gray,gray,gray,255};
            eyes[0][i][3]=uint16_t(0x3600+(x%7));eyes[1][i][3]=uint16_t(0x3900+(y%11));
        }
    }
};
struct Result {std::array<Colors,2> eyes;std::array<uint32_t,n> flags;};
double value(uint16_t raw) {
    const unsigned e=(raw>>10)&31,m=raw&1023;
    if(e==31)return std::numeric_limits<double>::quiet_NaN();
    return std::ldexp(double(e?1024+m:m),e?int(e)-25:-24)*(raw&0x8000?-1:1);
}
void fail(const std::string& what) {throw std::runtime_error(what);}
template<class T> void put(const fs::path& file,const T& a) {
    std::ofstream stream(file,std::ios::binary);stream.exceptions(std::ios::failbit|std::ios::badbit);
    stream.write(reinterpret_cast<const char*>(&a),sizeof(a));
}
template<class T> void get(const fs::path& file,T& a) {
    if(fs::file_size(file)!=sizeof(a))fail("wrong result extent: "+file.string());
    std::ifstream stream(file,std::ios::binary);stream.exceptions(std::ios::failbit|std::ios::badbit);
    stream.read(reinterpret_cast<char*>(&a),sizeof(a));
}
void expected(const Result& r,unsigned x,unsigned y,unsigned flags,const std::string& what) {
    if(r.flags[at(x,y)]!=flags)fail(std::format("{} at ({},{}): flags={} expected={}",what,x,y,r.flags[at(x,y)],flags));
}
struct Runner {
    SurfaceKernel shader;
    fs::path work;
    unsigned cases{},filled{};
    Result run(const std::string& name,const Frame& f) {
        const auto in=work/name/"input",out=work/name/"result";fs::create_directories(in);
        {std::ofstream s(in/"size.txt");s.exceptions(std::ios::failbit|std::ios::badbit);s<<w<<' '<<h<<' '<<w<<' '<<h;}
        put(in/"constants.bin",f.params);put(in/"main.raw",f.original);
        put(in/"left.rgba16f",f.eyes[0]);put(in/"right.rgba16f",f.eyes[1]);
        put(in/"main.f32",f.depths[0]);put(in/"left.f32",f.depths[1]);put(in/"right.f32",f.depths[2]);
        shader.dispatch(in,out);
        Result r;get(out/"left.rgba16f",r.eyes[0]);get(out/"right.rgba16f",r.eyes[1]);get(out/"flags.u32",r.flags);
        for(size_t i=0;i<n;++i) {
            if(r.flags[i]&~3u)fail(name+": reserved flag set");
            for(unsigned eye=0;eye<2;++eye) {
                const auto& before=f.eyes[eye][i];const auto& after=r.eyes[eye][i];
                if(before[3]!=after[3])fail(name+": alpha changed");
                if(!(r.flags[i]&(1u<<eye))) {
                    if(after!=before)fail(name+": unflagged output changed");
                    continue;
                }
                if(before[0]||before[1]||before[2])fail(name+": native nonzero source modified");
                double peak=0;
                for(unsigned k=0;k<3;++k) {
                    const double channel=value(after[k]);
                    if(!std::isfinite(channel)||channel<0)fail(name+": invalid restored channel");
                    peak=std::max(peak,channel);
                }
                // The bound is in post-curve display-linear units; allow FP16 rounding.
                const double scaled=peak*f.params.gain,display=scaled/(1+scaled);
                if(!(display>0&&display<=.1601))fail(name+": restore outside display-space bound");
                ++filled;
            }
        }
        ++cases;
        return r;
    }
    void rejected(const std::string& name,const Frame& input) {
        auto r=run(name,input);
        if(std::any_of(r.flags.begin(),r.flags.end(),[](uint32_t m){return m!=0;}))fail(name+": accepted invalid frame");
    }
};
void valid_and_overlays(Runner& t) {
    Frame f;
    auto clean=t.run("dim-opaque",f);
    expected(clean,30,24,3,"dim, depth-matched black surface");
    expected(clean,30,1,0,"top content exclusion");expected(clean,30,h-2,0,"bottom content exclusion");
    // At identity the central neutral ramp should preserve its independent texture detail.
    for(unsigned eye=0;eye<2;++eye)
        if(!(value(clean.eyes[eye][at(26,24)][0])<value(clean.eyes[eye][at(34,24)][0])))
            fail("eligible reference detail did not survive");
    // Preserve a single positive native channel, including its exact bit pattern.
    for(unsigned y=17;y<=26;++y)for(unsigned x=13;x<=20;++x){
        f.eyes[0][at(x,y)][1]=0x0801;
        f.eyes[1][at(x+24,y)][2]=0x3a31;
    }
    auto preserved=t.run("preserve-source-and-partner",f);
    expected(preserved,16,21,0,"nonzero left plus partner veto");
    expected(preserved,40,21,0,"nonzero right plus partner veto");
    expected(preserved,29,24,3,"unrelated clean surface preserved");
    Frame overlays;
    for(unsigned y=15;y<=30;++y)for(unsigned x=10;x<=23;++x){
        overlays.original[at(x,y)]={248,248,248,255};
        overlays.original[at(x+28,y)]={112,31,30,255}; // strong chroma, under the white veto
    }
    auto masked=t.run("overlay-and-dark-neighbor",overlays);
    expected(masked,16,21,0,"bright overlay");expected(masked,45,21,0,"saturated overlay");
    expected(masked,31,21,3,"dim neighbor");
    Frame unlit;unlit.original.fill({0,0,0,255});t.rejected("black-primary",unlit);
}
void depth_cases(Runner& t) {
    constexpr std::array roles{"primary","left","right"};
    for(unsigned role=0;role<3;++role) {
        Frame f;
        for(unsigned y=14;y<=31;++y)for(unsigned x=13;x<=21;++x){
            f.depths[role][at(x,y)]=0;       // clear/missing depth
            f.depths[role][at(x+24,y)]=.05f;// nearer opaque occluder at 2 m
        }
        auto r=t.run(std::string("depth-")+roles[role],f);
        expected(r,17,22,0,"missing depth");expected(r,41,22,0,"different opaque surface");
        expected(r,36,22,0,"neighborhood touches depth discontinuity");
        expected(r,29,22,3,"unaffected neighboring surface");
    }
}
void pixel_boundary(Runner& t) {
    // The main view is 1.25 thousandths of a pixel to the right of both
    // eyes. Only the extra footprint on the left touches the occluder.
    Frame f;
    constexpr float shift=.00125f*2/w;
    for(int k:{0,1})f.params.transforms[k][12]=shift;
    for(int k:{4,5})f.params.transforms[k][12]=-shift;
    f.depths[0][at(27,22)]=.05f;
    f.depths[2][at(42,22)]=std::numeric_limits<float>::quiet_NaN();
    auto r=t.run("pixel-boundary",f);
    expected(r,29,22,0,"extra footprint must reject foreground");
    expected(r,30,22,3,"one pixel further must remain available");
    expected(r,42,22,0,"nonfinite opposite eye depth");
}
void gates(Runner& t) {
    auto gate=[&](const char* name,auto modify){Frame f;modify(f.params);t.rejected(name,f);};
    gate("denied",[](auto& p){p.accepted=0;});gate("invalid-permission",[](auto& p){p.accepted=2;});
    gate("zero-epoch",[](auto& p){p.frame=p.left=p.right=p.primary=0;});
    gate("stale-left",[](auto& p){--p.left;});gate("stale-right",[](auto& p){--p.right;});
    gate("stale-primary",[](auto& p){--p.primary;});
    gate("gain-zero",[](auto& p){p.gain=0;});gate("gain-too-low",[](auto& p){p.gain=1.f/1024;});
    gate("gain-too-high",[](auto& p){p.gain=8193;});
    gate("gain-nan",[](auto& p){p.gain=std::numeric_limits<float>::quiet_NaN();});
    gate("zero-strength",[](auto& p){p.strength=0;});
    gate("excess-strength",[](auto& p){p.strength=1.1f;});
}
void disparity(Runner& t) {
    Frame f;
    // Parallel cameras, reverse-Z: horizontal translation in clip space scales
    // with hardware depth. At 4 m each eye is offset 2 pixels from the primary;
    // at 8 m the offset is 1 pixel. Every matrix pair is reciprocal.
    constexpr float shift=2.f*2.f/(w*.025f);
    constexpr float signs[]{1,-1,2,-2,-1,1};
    for(unsigned i=0;i<6;++i)f.params.transforms[i][8]=signs[i]*shift;
    for(auto& z:f.depths)for(unsigned y=h/2;y<h;++y)for(unsigned x=0;x<w;++x)z[at(x,y)]=.0125f;
    const auto r=t.run("parallel-stereo-two-distances",f);
    for(auto [row,offset]:std::array<std::pair<unsigned,unsigned>,2>{{{17,2},{31,1}}}) {
        for(unsigned center=25;center<38;++center) {
            const unsigned lx=center-offset,rx=center+offset;
            expected(r,lx,row,3,"left view of reference landmark");
            expected(r,rx,row,3,"right view of reference landmark");
            const auto l=r.eyes[0][at(lx,row)][0],rr=r.eyes[1][at(rx,row)][0];
            if(std::abs(int(l)-int(rr))>2)fail("same world point differs after expected disparity");
            const auto colocated=r.eyes[1][at(lx,row)][0];
            if(std::abs(int(l)-int(colocated))<=2)fail("same screen pixel masqueraded as a stereo correspondence");
        }
    }
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc!=3)throw std::invalid_argument("usage: SurfaceRestoreRegression actual-shader.hlsl fixture-directory");
        ScratchDirectory scratch(argv[2]);
        Runner test{SurfaceKernel(argv[1],false),scratch.path()};
        valid_and_overlays(test);depth_cases(test);pixel_boundary(test);gates(test);disparity(test);
        std::wcout<<L"PASS "<<test.cases<<L" scenes, "<<uint64_t(test.cases)*2*n<<L" eye pixels checked, "
                  <<test.filled<<L" fills; calibrated disparities 4 px (4 m) and 2 px (8 m).\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
