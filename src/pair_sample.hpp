#pragma once
#include "stereo.hpp"
namespace flvr {
struct PairSample {
    unsigned samples{}, different{}, leftRange{}, rightRange{};
    bool usable() const { return different >= 2 && leftRange >= 8 && rightRange >= 8; }
};

// A startup check for empty/duplicated output. Pixel differences alone do not
// establish geometrically correct stereo. Both inputs must be PS-readable.
PairSample sample_pair(const StereoPair& pair, ID3D12CommandQueue* queue);
}
