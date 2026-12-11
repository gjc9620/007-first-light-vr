#include "stereo.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void expect(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Call {
    vr::EVREye eye;
    vr::ETextureType type;
    vr::EColorSpace color;
    vr::D3D12TextureData_t data;
};

class RecordingRuntime final : public flvr::SceneRuntime {
public:
    bool validPose = true;
    bool failRight = false;
    unsigned clears = 0;
    std::vector<Call> calls;
    vr::EVRCompositorError wait_pose(vr::TrackedDevicePose_t& pose) override {
        pose.bPoseIsValid = validPose;
        pose.bDeviceIsConnected = true;
        pose.mDeviceToAbsoluteTracking.m[1][3] = 1.6f;
        return vr::VRCompositorError_None;
    }
    flvr::EyeView view(vr::EVREye eye, float nearMetres, float farMetres) override {
        flvr::EyeView result{};
        result.eyeToHead.m[0][3] = eye == vr::Eye_Left ? -.032f : .032f;
        result.projection.m[2][2] = farMetres;
        result.projection.m[2][3] = nearMetres;
        return result;
    }
    vr::EVRCompositorError submit(vr::EVREye eye, const vr::Texture_t& image) override {
        expect(image.eType == vr::TextureType_DirectX12 && image.handle, "Expected a D3D12 texture descriptor");
        calls.push_back({eye, image.eType, image.eColorSpace, *static_cast<const vr::D3D12TextureData_t*>(image.handle)});
        return failRight && eye == vr::Eye_Right ? vr::VRCompositorError_InvalidTexture : vr::VRCompositorError_None;
    }
    void clear_frame() override { ++clears; }
};
}

void test_scene_submit(const flvr::StereoPair& original, ID3D12CommandQueue* queue) {
    auto backend = std::make_unique<RecordingRuntime>();
    auto& recorded = *backend;
    flvr::SceneOutput scene(std::move(backend));
    flvr::Views views{};
    auto pair = original;
    auto submit = [&] { scene.submit(pair, queue, vr::ColorSpace_Linear); };
    auto reject = [&] {
        try { submit(); } catch (const std::runtime_error&) { return; }
        throw std::runtime_error("SceneOutput unexpectedly accepted the submission");
    };
    auto check_pair = [&](size_t first) {
        expect(recorded.calls.size() == first + 2, "Expected exactly two runtime Submit calls");
        for (size_t i = 0; i < 2; ++i) {
            const auto& c = recorded.calls[first + i];
            expect(c.eye == (i ? vr::Eye_Right : vr::Eye_Left), "Eyes submitted out of order");
            expect(c.type == vr::TextureType_DirectX12 && c.color == vr::ColorSpace_Linear, "Texture descriptor changed");
            expect(c.data.m_pResource == (i ? pair.right.texture : pair.left.texture), "Wrong eye surface");
            expect(c.data.m_pCommandQueue == queue && c.data.m_nNodeMask == queue->GetDesc().NodeMask, "Wrong queue or node mask");
        }
    };
    auto begin = [&] { return scene.begin(pair.left.tick, .05f, 500.f, views); };

    reject();
    expect(begin(), "Pose acquisition failed");
    expect(views.headToTracking.m[1][3] == 1.6f && views.left.eyeToHead.m[0][3] == -.032f &&
           views.right.eyeToHead.m[0][3] == .032f && views.left.projection.m[2][3] == .05f &&
           views.right.projection.m[2][2] == 500.f, "Pose, eye order or frustum changed");
    ++pair.left.tick; ++pair.right.tick;
    reject();
    pair = original;
    submit();
    check_pair(0);
    reject();
    expect(recorded.calls.size() == 2 && recorded.clears == 0, "Duplicate submission reached compositor");

    ++pair.left.tick; ++pair.right.tick;
    expect(begin(), "Failed to start the second pair");
    recorded.failRight = true;
    reject();
    check_pair(2);
    expect(recorded.clears == 1, "Partial submission did not clear the frame");
    reject();
    expect(recorded.calls.size() == 4 && recorded.clears == 1, "Failed pair could be reused");

    ++pair.left.tick; ++pair.right.tick;
    recorded.validPose = false;
    expect(!begin(), "Invalid tracking produced a frame");
    reject();
    recorded.validPose = true;
    recorded.failRight = false;
    expect(begin(), "Tracking did not recover");
    submit();
    check_pair(4);
    expect(recorded.clears == 1, "Unexpected frame clear after recovery");
    std::cout << "PASS: SceneOutput validated pose, ordered D3D12 descriptors, partial-failure cleanup and recovery.\n";
}
