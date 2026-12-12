// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>

namespace flvr::preview {
// Each cell is a packed sample of the game's original color before exposure.
// Two different render targets can contain the same sky when a sector is absent.
class StereoContent {
    bool initialized{}, candidate{}, visible{};
    uint64_t since{}, latest{};
public:
    unsigned differing{};
    bool active() const { return visible; }
    void observe(const std::array<std::array<uint32_t,256>,2>& eyes, uint64_t ms) {
        uint32_t majority[2]{};
        unsigned votes[2]{};
        differing=0;
        for(unsigned i=0;i<256;++i) {
            differing+=eyes[0][i]!=eyes[1][i];
            for(unsigned side=0;side<2;++side) {
                const auto color=eyes[side][i];
                if(!votes[side])majority[side]=color;
                if(color==majority[side])++votes[side];else --votes[side];
            }
        }
        unsigned varied[2]{};
        for(unsigned side=0;side<2;++side)
            for(auto color:eyes[side])varied[side]+=color!=majority[side];
        const bool usable=differing>=8 && varied[0]>=26 && varied[1]>=26;
        if(initialized && ms-latest>300){visible=false;initialized=false;}
        if(!initialized || candidate!=usable) {
            since=ms;candidate=usable;initialized=true;
        }
        latest=ms;
        if(candidate!=visible && ms-since>=(candidate?150u:650u))visible=candidate;
    }
};
}
