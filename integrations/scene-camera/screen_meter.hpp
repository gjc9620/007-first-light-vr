// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3d12.h>
#include <dxgi1_6.h>
#include <cstdint>
#include <memory>

namespace flvr::screen {
inline constexpr unsigned width = 96, height = 64, slot_count = 3;
struct Stamp {
    std::uint64_t generation{}, epoch{}, present{};
    bool operator==(const Stamp&) const = default;
};
enum class Acquire { only_if_ready, enqueue_gpu_wait };
class Meter;
class Lease {
    friend class Meter;
    const Meter* owner_{};
    unsigned slot_{};
    std::uint64_t value_{};
    ID3D12Resource* texture_{};

  public:
    Lease() = default;
    Lease(const Lease&) = delete;
    Lease& operator=(const Lease&) = delete;
    ID3D12Resource* texture() const noexcept { return texture_; }
};
// Pass the SDK swapchain creation queue and the original game/eye DIRECT queue, respectively.
// Published Streamline proxies are unwrapped. The same native device is mandatory.
class Meter {
    struct Impl;
    std::unique_ptr<Impl> impl_;

  public:
    Meter(ID3D12CommandQueue* sdkSwapQueue, ID3D12CommandQueue* eyeQueue);
    ~Meter() noexcept;
    Meter(const Meter&) = delete;
    Meter& operator=(const Meter&) = delete;
    // Only in SDK OnDraw2D before SDK submission, with verified primary SDR swap/PRESENT.
    // Set sdrVerified from actual game HDR settings and output. Caller serializes Present/Resize.
    bool publish(IDXGISwapChain3* swap, ID3D12CommandQueue* currentCreationQueue, Stamp stamp, bool sdrVerified);
    // On success Lease::texture() is RGBA16F GENERIC_READ. Sample or copy on the original
    // consumer queue only. After submitting that list, explicitly finish the lease.
    bool acquire(Stamp exact, Lease& out, Acquire mode = Acquire::only_if_ready);
    // Also finish when discarding a never-submitted command list. GPU errors invalidate the
    // lease, disable this meter and propagate to the caller, who can keep ordinary eye exposure.
    void finish(Lease& lease);
    // Release an unclaimed publication. Returns false for an unowned or already leased stamp.
    bool discard(Stamp exact);
    // Stop publishing and acquiring, then poll without waiting for CPU locks or GPU work.
    // Finish any acquired lease after submitting (or permanently discarding) its command list.
    // Destroy after this returns true. Final teardown requires all callback users to have stopped.
    bool try_retire() noexcept;
};
} // namespace flvr::screen
