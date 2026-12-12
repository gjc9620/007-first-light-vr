// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cstdint>

namespace flvr::letterbox {
// The game thread checks the reflected field. Present only needs a fresh
// positive for its own live session. No SDK object crosses this boundary.
class ChoiceSignal {
    std::atomic<std::uint64_t> generation{}, observed{};
public:
    // Writes are serialized by the conversation registry.
    void publish(std::uint64_t live,std::uint64_t now,bool shown) {
        if(!shown||!live||!now){generation.store(0);return;}
        if(generation.load()!=live)generation.store(0);
        observed.store(now);
        generation.store(live);
    }
    template<class Clock>
    bool fresh(std::uint64_t live,Clock clock) const {
        if(!live||live!=generation.load())return false;
        const auto t=observed.load();
        // Sample the clock after the producer timestamp. A publish that
        // raced a caller's earlier timestamp could otherwise look future-dated.
        const auto now=clock();
        return t<=now&&now-t<=250&&live==generation.load();
    }
    bool active(std::uint64_t live,std::uint64_t now) const {
        return fresh(live,[now]{return now;});
    }
};
}
