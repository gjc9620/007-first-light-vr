// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "exposure_control.hpp"
#include <array>
#include <cstddef>

namespace flvr::preview::night {
// Exposure evidence only. Never replace pixels in an eye with the primary.
struct Levels {
    float middle{},high{};
    bool dark() const noexcept {
        return middle>=.004f && middle<=.035f && high>=middle*1.2f && high<=.12f;
    }
};
struct Primary {
    uint64_t serial{},captured{};
    Levels levels{};
};
struct Request {
    uint64_t surface{},sample{};
    unsigned scene{};
    Primary primary{};
};
struct Key {
    uint64_t rig{},camera{},profile{},surface{};
    unsigned scene{};
    std::array<std::uintptr_t,2> owners{};
    bool operator==(const Key&) const=default;
    bool valid() const noexcept {
        return rig&&camera&&profile&&surface&&scene&&owners[0]&&owners[1]&&owners[0]!=owners[1];
    }
};

// The middle 52 x 26 cells of the existing primary grid. Drop most HUD
// margins. RGB codes are from an SDR swap chain, not linear eye values.
inline Levels primary(const unsigned char* rows,size_t stride,unsigned width,bool bgra) {
    static const auto linear=[] {
        std::array<float,256> t{};
        for(unsigned i=0;i<t.size();++i){
            const float x=i/255.f;
            t[i]=x<=.04045f?x/12.92f:std::pow((x+.055f)/1.055f,2.4f);
        }
        return t;
    }();
    if(!rows||width<64||stride<4ull*width)return {};
    std::array<float,52*26> data{};
    unsigned n=0;
    for(unsigned y=5;y<31;++y)for(unsigned x=6;x<58;++x){
        const auto* c=rows+y*stride+4*((2*x+1)*width/128);
        data[n++]=.2126f*linear[c[bgra?2:0]]+.7152f*linear[c[1]]+.0722f*linear[c[bgra?0:2]];
    }
    auto mid=data.begin()+data.size()/2,high=data.begin()+data.size()*4/5;
    std::nth_element(data.begin(),mid,data.end());
    std::nth_element(mid+1,high,data.end());
    return {*mid,*high};
}

// Unpack the existing 16 x 16 source witness. Its shader truncates
// positive half floats to 6, 6 and 5 mantissa bits respectively.
inline float component(unsigned bits) noexcept {
    const unsigned exp=bits>>6;
    if(exp==31)return -1.f;
    if(!exp)return float(bits)*0x1p-20f;
    return float(64+(bits&63)) * float(1u<<(exp-1)) * 0x1p-20f;
}
using Samples=std::array<std::array<uint32_t,256>,2>;
inline float estimate(const Samples& pair,const Levels& sdr) noexcept {
    if(!sdr.dark())return 0;
    struct Value {float y,peak;};
    std::array<std::array<Value,32>,2> center{};
    float sum=0,weight=0;
    unsigned useful=0,different=0,inside=0;
    for(unsigned j=0;j<256;++j){
        const unsigned x=j%16,y=j/16;
        const bool central=x>=4 && x<12 && y>=6 && y<10;
        float yPair=0;
        different+=pair[0][j]!=pair[1][j];
        for(unsigned side=0;side<2;++side){
            const auto p=pair[side][j];
            const float r=component(p&2047),g=component((p>>11)&2047),b=component((p>>22)<<1);
            if(r<0||g<0||b<0)return 0;
            const float l=.2126f*r+.7152f*g+.0722f*b;
            yPair+=l*.5f;
            if(central)center[side][inside]={l,std::max({r,g,b})};
        }
        inside+=central;
        if(yPair<=1.e-7f)continue;
        const float u=(x+.5f)/8-1,v=(y+.5f)/8-1,w=1-.3f*(u*u+v*v);
        sum+=w*std::clamp(std::log2(yPair),-18.f,10.f);
        weight+=w;
        ++useful;
    }
    if(useful<220||different<8)return 0;
    // Approximate the steady state of the 16 x 12 GPU meter from this
    // coarser witness. Central contrast is statistical, not pixel alignment.
    const float gain=std::exp2(std::clamp(std::log2(.11f)-sum/weight,-8.f,13.f));
    float low=1.f,high=0;
    for(const auto& side:center){
        std::array<float,32> luma{};
        unsigned count=0;
        for(auto p:side)luma[count++]=p.y*gain/(1+p.peak*gain);
        std::sort(luma.begin(),luma.end());
        if(luma[5]<=.001f||luma[25]<1.25f*sdr.high)return 0;
        const float mid=(luma[15]+luma[16])*.5f;
        low=std::min(low,mid);high=std::max(high,mid);
    }
    if(low<.028f||high>low*1.8f||low<sdr.middle*1.65f)return 0;
    return std::clamp(std::log2(sdr.middle/low),-2.25f,0.f);
}

// Both GPU reads are already fence protected. Join only matching SDK
// Presents, regardless of which read completes first. A later pair may
// use the shared scalar, never an eye or primary from a previous pair.
class Controller {
    struct Cached {uint64_t serial{},ms{};Samples pixels{};};
    std::array<Cached,3> recent{};
    Key key{};
    uint64_t consumed{},lastTick{};
    ExposureControl smooth{};
public:
    void reset() noexcept { *this={}; }
    void remember(const Key& view,uint64_t serial,uint64_t ms,const Samples& values) noexcept {
        if(!serial||!ms||view!=key||!key.valid()||serial<=consumed)return;
        auto* oldest=&recent.front();
        for(auto& item:recent){
            if(item.serial==serial)return;
            if(item.serial<oldest->serial)oldest=&item;
        }
        if(oldest->serial<serial)*oldest={serial,ms,values};
    }
    float update(const Key& view,const Primary& p,uint64_t serial,uint64_t now) noexcept {
        if(!view.valid()){if(key.valid())reset();return 1.f;}
        if(view!=key||now<lastTick||now-lastTick>ExposureControl::expiryMs){
            reset();key=view;
        }
        if(!now||!serial)return 1.f;
        lastTick=now;
        if(p.serial>consumed&&p.serial<=serial&&p.captured&&p.captured<=now&&now-p.captured<=350){
            for(auto& item:recent)if(item.serial==p.serial){
                if(item.ms<p.captured||item.ms>now||item.ms-p.captured>100)break;
                consumed=p.serial;
                const float ev=estimate(item.pixels,p.levels);
                smooth.observe(p.serial,p.captured,now,{ev,ev<0?1.f:0.f,ev,0.f});
                break;
            }
        }
        return smooth.tick(now);
    }
    float stops() const noexcept {return smooth.stops();}
    uint64_t matched() const noexcept {return consumed;}
};
} // namespace flvr::preview::night
