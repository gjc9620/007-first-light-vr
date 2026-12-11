#pragma once
#include "stereo.hpp"
#include <array>
#include <wrl/client.h>

namespace flvr {

// Render-thread only. Keep the output alive until after VR_Shutdown and retire
// it before changing the engine's stereo resolution or output format.
class ArrayOutput {
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    struct Slot {
        Ptr<ID3D12CommandAllocator> allocator;
        Ptr<ID3D12GraphicsCommandList> list;
        Ptr<ID3D12Resource> source;
        std::array<Ptr<ID3D12Resource>, 2> eyes;
        uint64_t fenceValue{};
    };
    Ptr<ID3D12CommandQueue> queue;
    Ptr<ID3D12Device> device;
    Ptr<ID3D12Fence> fence;
    std::array<Slot, 3> slots;
    size_t index{};
    uint64_t serial{};
    bool pending{};
    StereoPair copy_impl(ID3D12Resource* array, D3D12_RESOURCE_STATES state,
                         const D3D12_BARRIER_LAYOUT* layout, uint64_t tick);
public:
    explicit ArrayOutput(ID3D12CommandQueue* queue);
    ~ArrayOutput();
    ArrayOutput(const ArrayOutput&) = delete;
    ArrayOutput& operator=(const ArrayOutput&) = delete;
    StereoPair copy(ID3D12Resource* array, D3D12_RESOURCE_STATES sourceState, uint64_t tick);
    StereoPair copy_layout(ID3D12Resource* array, D3D12_BARRIER_LAYOUT layout, uint64_t tick);
    void finish();
};
}
