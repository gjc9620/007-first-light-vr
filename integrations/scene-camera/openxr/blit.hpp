// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3d12.h>
#include <array>
#include <memory>
#include <span>
#include <stdexcept>
#include <vector>
#include <wrl/client.h>

namespace flvr::oxr {
// An immutable RTV for one enumerated swapchain image. A chain shares one
// descriptor heap among its images; both the heap and resource are retained.
class BlitTarget {
public:
    ID3D12Resource* resource() const noexcept { return image_.Get(); }
private:
    friend class Blitter;
    Microsoft::WRL::ComPtr<ID3D12Resource> image_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap_;
    Microsoft::WRL::ComPtr<IUnknown> device_;
    D3D12_CPU_DESCRIPTOR_HANDLE rtv_{};
    DXGI_FORMAT format_{};
    UINT pipeline_{}, width_{}, height_{};
};

// Position in source UV space. Scale maps the distance to a 1080-line
// reference screen so the cursor has the same angular size on both eyes.
struct CursorOverlay {
    float u{},v{},scaleX{},scaleY{};
};

struct Blit {
    ID3D12Resource* source;
    ID3D12Resource* target;
    DXGI_FORMAT targetFormat;
    float u0,v0,u1,v1;
    bool sdr;
    // Optional for callers with transient targets. Valid until render returns.
    const BlitTarget* prepared{};
    // Optional clip-space theatre corners (TL, TR, BL, BR). The homogeneous
    // coordinates keep texture interpolation correct for canted displays.
    const std::array<float,16>* panel{};
    CursorOverlay cursor{};
    bool hud{}; // Alpha-blend SDR instruments over an existing eye without clearing.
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
    std::vector<BlitTarget> prepare_targets(std::span<ID3D12Resource* const> images, DXGI_FORMAT view) const;
    void render(std::span<const Blit> images, ProducerPoint producer = {});
    // Complete all outstanding work and drop held swapchain references before teardown.
    void drain();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
