// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "letterbox_policy.hpp"
#include <cstdint>

namespace flvr::letterbox {
// Bright face against dark water in the scripted Clover close-up. The
// primary grid is too coarse to identify a key or a controller glyph.
inline bool submerged_closeup(const ApertureGrid& grid) noexcept {
    static_assert(apertureRows==36 && apertureColumns==64);
    unsigned top{},water{},subject{},edge{};
    for(unsigned y=0;y<4;++y)
        for(auto level:grid[y])top+=level>2;
    if(top<64)return false;
    for(unsigned y=0;y<6;++y)
        for(unsigned x=0;x<16;++x){
            water+=grid[y][x+8];
            edge+=grid[y][x+48];
        }
    if(water<4*96 || water>10*96)return false;
    for(unsigned y=6;y<18;++y)
        for(unsigned x=32;x<48;++x)subject+=grid[y][x];
    // A 12-level difference between mean subject and upper-right water.
    return subject>=18*192 && subject<=72*192 && subject>=2*edge+12*192;
}

class Underwater {
    std::uint64_t live{},surface{},lastSerial{},lastRead{},firstHit{},lastHit{};
    unsigned hits{};
    bool holding{};
public:
    bool active() const noexcept {return holding;}

    void advance(std::uint64_t session,std::uint64_t token,std::uint64_t now,bool eligible) noexcept {
        if(!eligible || !session || !token){*this={};return;}
        if(live!=session || surface!=token || now<lastRead){
            *this={};
            live=session;
            surface=token;
        }
        if(now-lastRead>400)hits=0;
        // After the last prompt the close-up cuts to bubbles, a fade and
        // then the widescreen surfacing shot. Keep the same, still updating
        // primary long enough for the widescreen detector to take over.
        if(holding && (now-lastRead>=950 || now-lastHit>=16000))holding=false;
    }

    void observe(std::uint64_t token,std::uint64_t serial,std::uint64_t captured,
                 std::uint64_t now,const ApertureGrid& grid) noexcept {
        if(!live || token!=surface || serial<=lastSerial || captured<=lastRead ||
           captured>now || now-captured>350)return;
        if(captured-lastRead>400)hits=0;
        lastRead=captured;
        lastSerial=serial;
        if(!submerged_closeup(grid)){
            hits=0;
            return;
        }
        lastHit=captured;
        if(!hits)firstHit=captured;
        if(hits<3)++hits;
        if(hits>=3 && captured-firstHit>=240)holding=true;
    }
};
}
