// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
#include <array>
#include <d3d12.h>
#include <wrl/client.h>

namespace flvr {
// One instance belongs to one GPU in-flight slot. Reuse or destroy a slot
// only after its queue fence has completed, including compositor submission.
// The caller supplies two final game colors already readable by a pixel shader.
class LinearEyeSlot {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D12Device> device;
    Ptr<ID3D12DescriptorHeap> srvs, rtvs;
    std::array<Ptr<ID3D12Resource>,2> inputs, outputs;
    Ptr<ID3D12Resource> lastGain;
    bool gainBound{};
    UINT width{},height{};
    void bindInputs(const std::array<ID3D12Resource*,2>& images,IUnknown* expectedDevice);
    friend class PackedEyeConverter;
public:
    explicit LinearEyeSlot(ID3D12Device* device);
    LinearEyeSlot(const LinearEyeSlot&)=delete;
    LinearEyeSlot& operator=(const LinearEyeSlot&)=delete;
    LinearEyeSlot(LinearEyeSlot&&) noexcept=default;
    LinearEyeSlot& operator=(LinearEyeSlot&&) noexcept=default;
    ID3D12Resource* output(unsigned eye) const { return outputs.at(eye).Get(); }
};
class PackedEyeConverter {
    Microsoft::WRL::ComPtr<ID3D12Device> device;
    Microsoft::WRL::ComPtr<IUnknown> deviceIdentity;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
public:
    explicit PackedEyeConverter(ID3D12Device* device);
    // Keep the same device checks, resource lifetime and ready-to-use
    // allocations while theatre owns the display. No eye pixels are written.
    void prepare(LinearEyeSlot& slot,const std::array<ID3D12Resource*,2>& packed) const;
    // Use an otherwise empty DIRECT list, after both game writes. This draw
    // leaves inputs untouched and outputs in PIXEL_SHADER_RESOURCE for OpenVR.
    void record(ID3D12GraphicsCommandList* list,LinearEyeSlot& slot,
                const std::array<ID3D12Resource*,2>& packed,ID3D12Resource* sharedGain=nullptr,float referenceScale=1.f) const;
};
}
