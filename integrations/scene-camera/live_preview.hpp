// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <filesystem>
#include <string>
#include "headset_projection.hpp"
#include "reference_frame.hpp"
#include "optical_extent.hpp"
#include "render_resolution.hpp"
struct ID3D12CommandQueue;
struct ID3D12Resource;

namespace flvr::preview {
// The render thread offers both source textures and their native view epochs.
// The runtime worker owns pose waits, GPU slots and compositor submissions.
class Stream {
    struct Impl;
    std::unique_ptr<Impl> state_;
public:
    Stream();
    ~Stream();
    Stream(const Stream&)=delete;
    void use_openxr(RenderResolution resolution={});
    void show_hud(bool visible);
    bool prepare_eye_queue(ID3D12CommandQueue* queue);
    bool needs_primary() const;
    void primary(const ReferenceFrame&,uint64_t serial);
    void select(uint64_t activeRigGeneration);
    // Only a confirmed transition on the current stereo generation can change routing.
    bool letterbox_theatre(uint64_t generation,uint64_t serial,bool enabled);
    // Configure once, before registering frame callbacks. Disabled by default.
    bool configure_timing(const std::filesystem::path& directory) noexcept;
    bool begin_timing() noexcept;
    void timing_present(uint64_t serial,uint64_t drawBeginNs) noexcept;
    void timing_error() noexcept;
    // Call on the game thread to configure the two owned camera frusta and local poses.
    bool camera_profile(float targetAspect,CameraProfile& out,float verifiedProjectionAspect=0.f,
                        OpticalExtent* sizes=nullptr,bool alignMeter=false);
    bool offer(ID3D12CommandQueue* lockedDirectQueue,std::array<ID3D12Resource*,2> currentOwners,
               std::array<int,2> selectedLayouts,uint64_t generation,uint64_t presentSerial,uint64_t observedGameUpdate,
               std::array<uint64_t,2> viewEpochs={},uint64_t rendererEpoch=0,uint64_t appliedProfile=0,
               const ReferenceFrame& reference={},uint64_t drawBeginNs=0);
    bool failed(uint64_t generation) const;
    std::string status() const;
    void stop();
};
}
