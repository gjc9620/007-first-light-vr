// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3d12.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <future>
#include <string>

namespace flvr::capture {
// One explicitly requested frame in the game's DXGI Present callback. Caller revalidates
// both active destination owners, their current single-subresource shader layouts
// and the Direct queue after the game's relevant producer batches have been enqueued.
// All command recording and enqueueing happens before return. The future retains
// everything needed until the fence completes and the two images are committed.
std::future<std::string> at_present(std::array<ID3D12Resource*,2> colors, std::array<int,2> layouts,
                                    ID3D12CommandQueue* directQueue, std::uint64_t observedUpdate,
                                    std::filesystem::path folder);
}
