// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3d12.h>
#include <memory>
#include <span>
#include <stdexcept>

namespace flvr::oxr {
struct Blit {
    ID3D12Resource* source;
    ID3D12Resource* target;
    DXGI_FORMAT targetFormat;
    float u0,v0,u1,v1;
    bool sdr;
};

// A value already signaled or enqueued by the producer. Leave empty when the
// input was produced on the same queue. The blitter retains the fence in flight.
struct ProducerPoint {
    ID3D12Fence* fence{};
    UINT64 value{};
};

class BlitBusy : public std::runtime_error {
public:
    BlitBusy() : std::runtime_error("OpenXR blit queue is full") {}
};

// Call from one submission thread, on the DIRECT queue bound to the XR session.
// The caller has waited for each acquired XR color image. It enters and leaves
// in RENDER_TARGET. PackedEyeConverter outputs stay in PIXEL_SHADER_RESOURCE.
// SDR inputs are sRGB-encoded bytes in COMMON and return to COMMON.
class Blitter {
public:
    explicit Blitter(ID3D12CommandQueue* queue);
    ~Blitter();
    // On the single submission thread, a free slot stays available until render().
    bool available() const;
    void render(std::span<const Blit> images, ProducerPoint producer = {});
    // Complete all outstanding work and drop held swapchain references before teardown.
    void drain();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
