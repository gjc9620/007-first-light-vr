// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <d3d12.h>
#include <memory>

namespace flvr::meter {
// Includes no queue submission, CPU readback or wait. All recordings from one
// instance must execute serially on the same DIRECT queue, in recording order.
class FixedMeter {
public:
    explicit FixedMeter(ID3D12Device* device, unsigned slots = 3);
    ~FixedMeter();
    FixedMeter(const FixedMeter&) = delete;
    FixedMeter& operator=(const FixedMeter&) = delete;

    // The caller has retired this slot's fence and ordered all source writers.
    // Every source has one mip/slice/sample. Default eyes and gain enter and
    // leave in PIXEL_SHADER_RESOURCE. A primary in GENERIC_READ is sampled
    // without transitions and retained in its cross-queue read state.
    // Primary is linear RGBA16F 96x64; aspect refers to the
    // actual primary viewport, not the 96x64 thumbnail. Eyes are native R11,
    // and gain is the current uncorrected 1x1 R16_FLOAT legacy shared exposure.
    // Set eyesInSharedShaderLayout only when both eyes are already in enhanced
    // D3D12_BARRIER_LAYOUT_SHADER_RESOURCE with SHADER_RESOURCE access. Caller
    // orders the previous write against PIXEL_SHADING | COMPUTE_SHADING, and
    // orders these reads against any later writer. No legacy eye transition
    // is then emitted; both remain in the supplied shader-resource layout.
    void record(ID3D12GraphicsCommandList* list, unsigned slotIndex,
                ID3D12Resource* primaryThumbnail96x64, std::array<ID3D12Resource*,2> eyes,
                ID3D12Resource* gain, float primaryVFOV, float eyeVFOV, float primaryAspect,
                D3D12_RESOURCE_STATES primaryState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                bool eyesInSharedShaderLayout = false);

    // Borrowed 1x1 RGBA32F: (target extra EV, accepted 0/1, raw EV, reason).
    // Same slot/queue lifetime as the recorded inputs. On rejection target EV
    // is exactly zero. Reasons: 0 accepted, 1 dark/clipped, 2 sparse structure,
    // 3 excessive EV, 4 inconsistent regions, 5 chroma, 6 dead band, 7 invalid
    // projection or legacy gain. The raw EV is for diagnostics only.
    // The output becomes defined only after the first record has executed.
    ID3D12Resource* output(unsigned slotIndex) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
