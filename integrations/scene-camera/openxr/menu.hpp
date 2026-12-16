// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <cstdint>
#include <memory>

namespace flvr::oxr {
struct MenuImage {
    Microsoft::WRL::ComPtr<ID3D12Resource> image;
    std::uint64_t serial{};
    // Keep this lease until all uses of image have been submitted on the
    // original DIRECT queue, with image returned to COMMON. Copies share it.
    std::shared_ptr<void> lease;
    HWND window{};
    DXGI_SCALING scaling{DXGI_SCALING_STRETCH};
};

// The owner serializes offer/take/reset. A MenuImage may outlive this queue.
class MenuQueue {
public:
    MenuQueue();
    ~MenuQueue();
    bool offer(ID3D12CommandQueue* queue, IDXGISwapChain3* swap, std::uint64_t serial);
    MenuImage take();
    // The consumer will submit all reads to this same native DIRECT queue.
    // Copy submission suffices here. Other consumers must use take().
    MenuImage take_on(ID3D12CommandQueue* exactQueue,std::uint64_t minimumSerial);
    void reset();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
