// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <d3d12.h>
#include <wrl/client.h>

namespace flvr {
// All calls belong to one Direct queue, submitted in recording order. The caller
// owns three fenced slots and supplies both textures in pixel-readable layouts.
class StereoExposure {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D12Device> device;
    Ptr<ID3D12RootSignature> root;
    Ptr<ID3D12PipelineState> pipeline;
    Ptr<ID3D12DescriptorHeap> rtvs;
    std::array<Ptr<ID3D12Resource>,2> history;
    struct Slot { Ptr<ID3D12DescriptorHeap> heap;std::array<Ptr<ID3D12Resource>,2> inputs; };
    std::array<Slot,3> slots;
    unsigned writeIndex{};
    bool validHistory{};
public:
    explicit StereoExposure(ID3D12Device* gpu);
    ID3D12Resource* record(ID3D12GraphicsCommandList* cmd,unsigned slotIndex,
           const std::array<ID3D12Resource*,2>& colors,float elapsedSeconds,float compensationEV=0.f,
           std::array<UINT,2> symmetricInset={});
};
}
