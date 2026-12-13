// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace flvr::letterbox {
// In basic training the chapter name appears over an already playable
// picture. Require independent positive reads on the same primary. Never
// prolong an existing opening film or reuse votes across camera changes.
class ArrivalTitle {
    std::uint64_t live{},surface{},lastSerial{},lastRead{},firstHit{},lastHit{},entered{};
    unsigned hits{};
    bool spent{};
public:
    bool active() const {return entered!=0;}

    void advance(std::uint64_t session,std::uint64_t token,std::uint64_t now,bool atArrival) {
        if(live!=session || surface!=token) {
            const bool consumed=session&&live==session&&spent;
            *this={};
            live=session;surface=token;spent=consumed;
        }
        if(!atArrival || now<lastRead || now-lastRead>400)hits=0;
        // Three nominal 150 ms polls without a match release the hold.
        // Even a static title-like HUD cannot hold the screen indefinitely.
        if(entered && (!atArrival || now<lastRead || now<entered || now-entered>=8500 ||
                       now<lastHit || now-lastHit>=600))entered=0;
    }

    void observe(std::uint64_t token,std::uint64_t serial,std::uint64_t captured,
                 std::uint64_t now,bool eligible,bool full,bool title) {
        if(!live||!surface||token!=surface||serial<=lastSerial||captured<=lastRead||
           captured>now||now-captured>350)return;
        if(captured-lastRead>400)hits=0;
        lastRead=captured;lastSerial=serial;
        if(!eligible||!full||!title) {
            hits=0;
            if(entered && captured-lastHit>=450)entered=0;
            return;
        }
        if(spent&&!entered)return;
        lastHit=captured;
        if(!hits)firstHit=captured;
        if(hits<3)++hits;
        if(!spent && hits>=3 && captured-firstHit>=240) {
            entered=captured;
            spent=true;
        }
    }
};
}
