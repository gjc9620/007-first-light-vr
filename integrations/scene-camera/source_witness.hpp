// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>

namespace flvr::witness {
constexpr UINT edge=16;
using Samples=std::array<std::array<uint32_t,edge*edge>,2>;
struct Stamp {
    std::array<uintptr_t,2> owners{};
    std::array<uint64_t,2> viewEpochs{};
    uint64_t global{},rig{},serial{},observedUpdate{};
    uint64_t camera{},profile{},sampledAt{},fullPrimary{};
};
struct Reading { Stamp stamp;Samples values; };
struct Difference {
    bool comparable{};
    std::array<bool,2> changed{};
    bool both() const {return comparable&&changed[0]&&changed[1];}
};
inline Difference compare(const Reading& previous,const Reading& current){
    const auto &a=previous.stamp,&b=current.stamp;
    if(!a.rig||a.rig!=b.rig||a.owners!=b.owners||!a.owners[0]||!a.owners[1]||a.owners[0]==a.owners[1]||
       !a.viewEpochs[0]||a.viewEpochs[0]!=a.viewEpochs[1]||b.viewEpochs[0]!=b.viewEpochs[1]||
       b.viewEpochs[0]!=a.viewEpochs[0]+1||b.global!=a.global+1||a.serial+1!=b.serial||
       !a.global||!b.global)return {};
    return {true,{previous.values[0]!=current.values[0],previous.values[1]!=current.values[1]}};
}
class Slot{
    template<class T>using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D12DescriptorHeap> srvs,rtv;
    Ptr<ID3D12Resource> target,readback;
    std::array<Ptr<ID3D12Resource>,2> inputs;
    std::array<D3D12_CPU_DESCRIPTOR_HANDLE,2> srvHandles{};
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 bytes{};
    friend class Sampler;
public:
    explicit Slot(ID3D12Device* device);
    Samples read_after_fence() const;
};
class Sampler{
    template<class T>using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D12Device> device;
    Ptr<ID3D12RootSignature> root;
    Ptr<ID3D12PipelineState> pso;
public:
    explicit Sampler(ID3D12Device* device);
    // The slot's previous queue fence must be complete before recording again.
    void record(ID3D12GraphicsCommandList* list,Slot& slot,const std::array<ID3D12Resource*,2>& eyes);
};
}
