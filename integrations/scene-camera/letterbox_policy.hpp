// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>

namespace flvr::letterbox {
using Grid = std::array<std::array<std::uint8_t,64>,12>;
enum class Picture { unknown, wide, full };

inline bool supported(unsigned width,unsigned height) {
    return width>=640 && width<=8192 && height>=360 && height<=4608 &&
           width*9==height*16;
}

// The Retail 16:9 SDR briefings have black bars about 12% high. Require
// both boundaries and lit content spread across the rows inside each edge.
// A fade, a black loading screen or just dark corners offer no evidence.
inline Picture classify(const Grid& samples) {
    unsigned solidBars{},litBars{};
    bool hasEdge[2]{},hasInterior[2]{},hasFlanks[2]{};
    for(unsigned y=0;y<samples.size();++y) {
        unsigned above4{},above12{},above16{},left{},right{};
        for(unsigned x=0;x<64;++x) {
            const auto code=samples[y][x];
            above4+=code>4;
            above12+=code>12;
            above16+=code>16;
            if(code>8) {
                left+=x<20;
                right+=x>=44;
            }
        }
        const unsigned side=y>=6;
        const unsigned row=side?11-y:y;
        if(row<4) {
            solidBars+=above4<=4 && !above12;
            litBars+=above16>=16 && left>=2 && right>=2;
        } else {
            if(row==4)hasEdge[side]=above12>=8;
            else hasInterior[side]=above16>=12;
            hasFlanks[side]|=left>=2 && right>=2;
        }
    }
    if(solidBars==8 && hasEdge[0] && hasEdge[1] && hasInterior[0] &&
       hasInterior[1] && hasFlanks[0] && hasFlanks[1])return Picture::wide;
    if(litBars>=3)return Picture::full;
    return Picture::unknown;
}

// Only the Present thread updates the detector. Completed reads can arrive
// late or out of order. A new stereo session starts without any old votes.
class Detector {
    std::uint64_t session{},serial{},last{},since{},lastWide{},first{};
    std::uint64_t startupAt{},opticalProfile{};
    unsigned width{},height{},votes{};
    Picture candidate{Picture::unknown};
    bool showing{},waitingForFull{};
public:
    void advance(std::uint64_t generation,std::uint64_t now,bool guardStartup=false,std::uint64_t profile=0) {
        if(generation!=session) {
            *this={};
            session=generation;
            waitingForFull=guardStartup;
            startupAt=now;
            opticalProfile=profile;
        } else if(last && (now<last || now-last>650)) {
            votes=0;
            candidate=Picture::unknown;
            showing=false;
        }
        if(showing && (now<lastWide || now-lastWide>6000))showing=false;
        if(waitingForFull && (now<startupAt || now-startupAt>=1800))waitingForFull=false;
    }
    void observe(std::uint64_t generation,std::uint64_t frame,std::uint64_t captured,
                 std::uint64_t now,unsigned w,unsigned h,const Grid& samples) {
        if(!generation || generation!=session || frame<=serial || !captured ||
           captured>now || now-captured>350 || captured<=last || !supported(w,h))return;
        serial=frame;
        if(!first)first=captured;
        if(w!=width || h!=height || (last && captured-last>400)) {
            width=w;height=h;votes=0;candidate=Picture::unknown;
        }
        last=captured;
        const auto vote=classify(samples);
        if(vote==Picture::unknown) {
            votes=0;
            candidate=vote;
            return;
        }
        if(vote==Picture::wide)lastWide=captured;
        if(candidate!=vote) {
            votes=0;since=captured;candidate=vote;
        }
        if(votes<9)++votes;
        if(vote==Picture::full && votes>=3 && captured-since>=300)waitingForFull=false;
        if(vote==Picture::wide && votes>=2 && captured-since>=110)showing=true;
        // The opaque 3D view can remain fully animated behind a video.
        // Brief fades or a bright flash near the border must not reveal it.
        if(vote==Picture::full && votes>=6 && captured-since>=1000)showing=false;
    }
    bool active() const {return showing;}
    // Arm only after identifying an SDR primary. A successful full-screen
    // run or timeout consumes this hold for the entire source generation.
    bool awaitingFull() const {return waitingForFull;}
    bool changedOptics(std::uint64_t profile) const {return profile && profile!=opticalProfile;}
    // At startup the theatre already owns the display. Keep it during
    // confirmation of the first wide sample, before any live pair is shown.
    bool startingWide(std::uint64_t now) const {
        return !showing && first && now>=first && now-first<=350 &&
               candidate==Picture::wide && since==first;
    }
};

// Stream state is protected by the existing submission lock. A scene or
// theatre transition cannot re-enable a queued eye pair from before it.
struct Routing {
    std::uint64_t boundary{};
    bool hold{};
    bool change(std::uint64_t selected,std::uint64_t generation,
                std::uint64_t present,bool next) {
        if(!generation || selected!=generation || !present || present<=boundary || hold==next)return false;
        hold=next;
        boundary=present;
        return true;
    }
    bool allows(std::uint64_t frame) const {return !hold && (!boundary || frame>boundary);}
};
} // namespace flvr::letterbox
