// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <d3d12.h>
#include <wrl/client.h>

namespace flvr::timing {
// One clock per native eye DIRECT queue. For each slot, serialize CPU access and
// finish its previous GPU work before reuse. Record markers 0..4 and resolve on
// the same list. Only read after that submission's existing fence has completed.
class GpuClock {
    static constexpr unsigned slots = 3, markers = 5;
    struct Recording {
        ID3D12GraphicsCommandList* list{};
        unsigned next{};
        bool resolved{};
    };
    std::array<Recording, slots> records{};
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> queries;
    Microsoft::WRL::ComPtr<ID3D12Resource> readback;
    const std::byte* mapped{};
    uint64_t frequency{};

public:
    explicit GpuClock(ID3D12CommandQueue* eyeDirect);
    ~GpuClock() noexcept;
    GpuClock(const GpuClock&) = delete;
    GpuClock& operator=(const GpuClock&) = delete;
    void mark(ID3D12GraphicsCommandList* list, unsigned slot, unsigned marker) noexcept;
    void resolve(ID3D12GraphicsCommandList* list, unsigned slot) noexcept;
    // Absolute nanoseconds in this queue's timestamp domain. All zeros on failure.
    std::array<uint64_t, 5> read_ns(unsigned slot) noexcept;
};
}
