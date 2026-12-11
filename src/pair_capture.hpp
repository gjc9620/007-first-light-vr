#pragma once
#include "stereo.hpp"
#include <filesystem>
#include <future>

namespace flvr {
std::filesystem::path private_capture_folder();

// Call only after the compositor accepted both eyes, on the same DIRECT queue
// and before retiring the ArrayOutput slot. Both textures enter and leave in
// PIXEL_SHADER_RESOURCE. The returned future owns the readback until completion.
std::future<std::filesystem::path> capture_submitted_pair(const StereoPair& pair,
    ID3D12CommandQueue* queue, int sourceSlot, std::filesystem::path folder);
}
