#include "stereo.hpp"
#include <wrl/client.h>
#include <cmath>
#include <stdexcept>
#include <string>

namespace flvr {
using Microsoft::WRL::ComPtr;

// Query COM identity rather than comparing possibly different interface pointers.
static ComPtr<IUnknown> device_of(ID3D12DeviceChild* child) {
    ComPtr<IUnknown> identity;
    if (FAILED(child->GetDevice(IID_PPV_ARGS(&identity))))
        throw std::runtime_error("Could not identify eye texture or queue device");
    return identity;
}

void validate_pair(const StereoPair& pair, ID3D12CommandQueue* queue) {
    if (!queue || queue->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT)
        throw std::runtime_error("Scene output requires the rendering DIRECT queue");
    auto l = pair.left.texture;
    auto r = pair.right.texture;
    if (!l || !r || l == r || pair.left.tick != pair.right.tick)
        throw std::runtime_error("Expected two independent eye surfaces from the same simulation tick");
    const auto device = device_of(queue);
    if (device_of(l).Get() != device.Get() || device_of(r).Get() != device.Get())
        throw std::runtime_error("Eye surfaces and queue belong to different D3D12 devices");

    const auto a = l->GetDesc();
    const auto b = r->GetDesc();
    auto suitable = [](const D3D12_RESOURCE_DESC& d) {
        return d.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.DepthOrArraySize == 1 &&
            d.SampleDesc.Count == 1 && !(d.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE);
    };
    if (!suitable(a) || !suitable(b) || a.Width != b.Width || a.Height != b.Height || a.Format != b.Format)
        throw std::runtime_error("Eye surfaces must be matching single-sample 2D color textures");
}

SceneOutput::SceneOutput(vr::IVRSystem& system, vr::IVRCompositor& compositor)
    : system(system), compositor(compositor) {}

bool SceneOutput::begin(uint64_t tick, float nearMetres, float farMetres, Views& out) {
    accepting = false;
    if (!(nearMetres > 0 && farMetres > nearMetres && std::isfinite(farMetres)))
        throw std::runtime_error("Invalid stereo frustum");
    vr::TrackedDevicePose_t pose{};
    if (compositor.WaitGetPoses(&pose, 1, nullptr, 0) != vr::VRCompositorError_None ||
        !pose.bPoseIsValid || !pose.bDeviceIsConnected) return false;
    auto view = [&](vr::EVREye eye) {
        return EyeView{system.GetEyeToHeadTransform(eye), system.GetProjectionMatrix(eye, nearMetres, farMetres)};
    };
    out = {pose.mDeviceToAbsoluteTracking, view(vr::Eye_Left), view(vr::Eye_Right)};
    currentTick = tick;
    accepting = true;
    return true;
}

void SceneOutput::submit(const StereoPair& pair, ID3D12CommandQueue* queue, vr::EColorSpace colorSpace) {
    if (!accepting || pair.left.tick != currentTick)
        throw std::runtime_error("The eye pair does not match the outstanding headset pose");
    validate_pair(pair, queue);
    accepting = false;
    auto send = [&](vr::EVREye eye, ID3D12Resource* texture) {
        vr::D3D12TextureData_t data{texture, queue, queue->GetDesc().NodeMask};
        vr::Texture_t desc{&data, vr::TextureType_DirectX12, colorSpace};
        const auto err = compositor.Submit(eye, &desc);
        if (err != vr::VRCompositorError_None) {
            compositor.ClearLastSubmittedFrame();
            throw std::runtime_error("SteamVR eye submission failed: " + std::to_string(err));
        }
    };
    send(vr::Eye_Left, pair.left.texture);
    send(vr::Eye_Right, pair.right.texture);
}
} // namespace flvr
