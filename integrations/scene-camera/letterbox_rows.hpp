// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>

struct IDXGISwapChain3;
struct ID3D12CommandQueue;
namespace flvr::letterbox {
struct Sample {
    std::uint64_t serial{}, generation{}, ms{};
    unsigned width{}, height{};
    std::array<std::array<std::uint8_t,64>,12> brightness{};
};

// Submit/poll on the serialized SDK Present thread. The caller verifies the
// SDR surface and supplies the queue used to create this swapchain. Advance
// generation when replacing the scene/surface. Destroy after callbacks stop.
class Reader {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    Reader();
    ~Reader() noexcept;
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
    bool submit(IDXGISwapChain3* swap, ID3D12CommandQueue* sdkQueue, std::uint64_t serial,
                std::uint64_t generation, std::uint64_t ms);
    std::optional<Sample> poll();
};
}
