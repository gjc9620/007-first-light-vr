// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>

namespace flvr::preview {
struct EyeExtent {
    uint32_t width, height;
    bool operator==(const EyeExtent&) const = default;
    constexpr uint64_t pixels() const { return uint64_t(width) * height; }
};
inline constexpr EyeExtent balanced{960, 704};
inline constexpr uint64_t maxEyePixels = 6u * 1024u * 1024u;

// Six RGBA16F output surfaces and two R11G11B10F engine sources require
// 56 bytes per pixel in the pair. Allow 128 bytes for transient render targets
// and leave additional headroom for the game. This is a sizing policy, not
// an estimate of the engine's exact allocations.
inline uint64_t eye_pixel_budget(uint64_t budgetBytes, uint64_t usedBytes) {
    constexpr uint64_t reserve = 256ull << 20;
    const auto free = budgetBytes - std::min(budgetBytes, usedBytes);
    const auto spendable = free - std::min(free, reserve);
    return std::clamp<uint64_t>(spendable / 128, balanced.pixels(), maxEyePixels);
}

// Retain the verified 15:11 camera/raster projection exactly.  A scale of
// 100 gives 1500x1100 with the Null driver's recommendation and crop.
inline EyeExtent recommended_extent(uint32_t width, uint32_t height, uint64_t availablePixels) {
    const auto limit = std::clamp(availablePixels, balanced.pixels(), maxEyePixels);
    const auto wanted = std::max({uint64_t(64), (uint64_t(width) + 14) / 15, (uint64_t(height) + 10) / 11});
    // Keep both dimensions divisible by four without stretching either eye.
    uint32_t scale = static_cast<uint32_t>(std::min<uint64_t>((wanted+3)/4, 4096 / (15*4))) * 4;
    while (uint64_t(165) * scale * scale > limit) scale-=4;
    return {15 * scale, 11 * scale};
}

// A live change in SteamVR's recommendation must survive repeated observations
// before replacing both entities. A rejected extent stays suppressed until
// the player changes modes or the runtime recommends another size.
struct DensitySelection {
    EyeExtent current{balanced};
    std::optional<EyeExtent> pending, rejected;
    uint64_t since{};
    bool native{};
    void set_mode(bool next) {
        if (native != next) { native=next; pending.reset(); rejected.reset(); }
    }
    std::optional<EyeExtent> next(EyeExtent wanted, uint64_t now) {
        if (!native) wanted=balanced;
        if (rejected && *rejected!=wanted) rejected.reset();
        if (rejected) wanted=balanced;
        if (wanted==current) { pending.reset(); return {}; }
        if (!native) return wanted;
        if (!pending || *pending!=wanted) { pending=wanted; since=now; return {}; }
        if (now-since<750) return {};
        return wanted;
    }
    void apply(EyeExtent wanted) {current=wanted; pending.reset();}
    void reject() {rejected=current; apply(balanced);}
};
}
