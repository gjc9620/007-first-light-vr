#pragma once

#include <cstdint>
#include <memory>
#include <d3d12.h>
#include <openvr.h>

namespace flvr {

struct EyeImage {
    ID3D12Resource* texture;
    uint64_t tick;
};

struct StereoPair {
    EyeImage left;
    EyeImage right;
};

// The caller owns these textures. Finish both eyes on this DIRECT queue and
// transition them to PIXEL_SHADER_RESOURCE before calling submit().
void validate_pair(const StereoPair& pair, ID3D12CommandQueue* queue);

struct EyeView {
    vr::HmdMatrix34_t eyeToHead;
    vr::HmdMatrix44_t projection;
};

struct Views {
    vr::HmdMatrix34_t headToTracking;
    EyeView left;
    EyeView right;
};

// These are the only runtime operations the paired-frame protocol needs.
class SceneRuntime {
public:
    virtual ~SceneRuntime() = default;
    virtual vr::EVRCompositorError wait_pose(vr::TrackedDevicePose_t& pose) = 0;
    virtual EyeView view(vr::EVREye eye, float nearMetres, float farMetres) = 0;
    virtual vr::EVRCompositorError submit(vr::EVREye eye, const vr::Texture_t& image) = 0;
    virtual void clear_frame() = 0;
};

// For a scene application which already owns an OpenVR session. All methods
// run on its presentation thread. Supply the simulation tick used by BOTH draws.
class SceneOutput {
    std::unique_ptr<SceneRuntime> runtime;
    uint64_t currentTick{};
    bool accepting{};
public:
    SceneOutput(vr::IVRSystem& system, vr::IVRCompositor& compositor);
    explicit SceneOutput(std::unique_ptr<SceneRuntime> runtime);
    bool begin(uint64_t tick, float nearMetres, float farMetres, Views& out);
    void submit(const StereoPair& pair, ID3D12CommandQueue* queue, vr::EColorSpace colorSpace);
};

} // namespace flvr
