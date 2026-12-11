// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <optional>

namespace flvr {
class CompletedSlot {
    int nextWrite_{-1};
public:
    bool arm(int nextWrite) {
        nextWrite_ = nextWrite;
        return nextWrite == 0 || nextWrite == 1;
    }
    std::optional<int> observe(int nextWrite) {
        if ((nextWrite != 0 && nextWrite != 1) || nextWrite == nextWrite_) return {};
        const int finished = 1 - nextWrite;
        nextWrite_ = nextWrite;
        return finished;
    }
};
}
