#pragma once
#include "stereo.hpp"
#include <filesystem>
#include <future>
#include <optional>

namespace flvr {
struct PairObservation {
    uint64_t advancingGameUpdate;
    float cameraBaselineMm;
};

std::filesystem::path private_capture_folder();

// Call only after the compositor accepted both eyes, on the same DIRECT queue
// and before retiring the ArrayOutput slot. Both textures enter and leave in
// PIXEL_SHADER_RESOURCE. The returned future owns the readback until completion.
std::future<std::filesystem::path> capture_submitted_pair(const StereoPair& pair,
    ID3D12CommandQueue* queue, int sourceSlot, std::filesystem::path folder,
    std::optional<PairObservation> observation = std::nullopt);
}
