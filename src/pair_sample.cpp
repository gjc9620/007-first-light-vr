#include "pair_sample.hpp"
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <system_error>

namespace flvr {
using Microsoft::WRL::ComPtr;
static void checked(HRESULT hr, const char* operation) {
    if (FAILED(hr)) throw std::system_error(static_cast<int>(hr), std::system_category(), operation);
}

PairSample sample_pair(const StereoPair& pair, ID3D12CommandQueue* queue) {
    validate_pair(pair, queue);
    auto desc = pair.left.texture->GetDesc();
    if (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM && desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM &&
        desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB && desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)
        throw std::runtime_error("The native pixel sample requires an 8-bit RGBA or BGRA pair");
    constexpr UINT columns = 32, rows = 18, points = columns * rows;
    constexpr UINT stride = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
    constexpr UINT64 bytes = 2 * points * stride;
    ComPtr<ID3D12Device> device;
    checked(queue->GetDevice(IID_PPV_ARGS(&device)), "get sampling device");
    D3D12_HEAP_PROPERTIES props{};
    props.Type = D3D12_HEAP_TYPE_READBACK;
    props.CreationNodeMask = props.VisibleNodeMask = queue->GetDesc().NodeMask;
    if (!props.CreationNodeMask) props.CreationNodeMask = props.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC buf{};
    buf.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buf.Width = bytes;
    buf.Height = buf.DepthOrArraySize = buf.MipLevels = buf.SampleDesc.Count = 1;
    buf.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> readback;
    checked(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&buf,D3D12_RESOURCE_STATE_COPY_DEST,
                                            nullptr,IID_PPV_ARGS(&readback)), "create eye sample readback");
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12Fence> fence;
    checked(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)), "sample allocator");
    checked(device->CreateCommandList(queue->GetDesc().NodeMask,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),
                                      nullptr,IID_PPV_ARGS(&cmd)), "sample list");
    checked(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)), "sample fence");
    std::array<ID3D12Resource*,2> images{pair.left.texture, pair.right.texture};
    for (UINT eye = 0; eye < 2; ++eye) {
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition = {images[eye],0,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE};
        cmd->ResourceBarrier(1,&barrier);
        D3D12_TEXTURE_COPY_LOCATION from{}, to{};
        from.pResource = images[eye];
        from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        to.pResource = readback.Get();
        to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        to.PlacedFootprint.Footprint = {desc.Format,1,1,1,D3D12_TEXTURE_DATA_PITCH_ALIGNMENT};
        for (UINT row = 0; row < rows; ++row) {
            const auto y = desc.Height * (2 * row + 1) / (2 * rows);
            for (UINT col = 0; col < columns; ++col) {
                const auto x = static_cast<UINT>(desc.Width * (2 * col + 1) / (2 * columns));
                to.PlacedFootprint.Offset = stride * (eye * points + row * columns + col);
                const D3D12_BOX box{x,y,0,x+1,y+1,1};
                cmd->CopyTextureRegion(&to,0,0,0,&from,&box);
            }
        }
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
        cmd->ResourceBarrier(1,&barrier);
    }
    checked(cmd->Close(), "close sampling list");
    ID3D12CommandList* lists[]{cmd.Get()};
    queue->ExecuteCommandLists(1,lists);
    checked(queue->Signal(fence.Get(),1), "signal eye sampling");
    checked(fence->SetEventOnCompletion(1,nullptr), "wait for eye sampling");
    checked(device->GetDeviceRemovedReason(), "verify eye sampling device");
    D3D12_RANGE range{0,bytes};
    void* mapped{};
    checked(readback->Map(0,&range,&mapped),"map eye samples");
    auto pixels = static_cast<const uint8_t*>(mapped);
    PairSample result{points};
    unsigned lo[2]{255,255}, hi[2]{};
    for (UINT point = 0; point < points; ++point) {
        auto a = pixels + stride * point;
        auto b = a + stride * points;
        const int diff = std::max({std::abs(a[0]-b[0]), std::abs(a[1]-b[1]), std::abs(a[2]-b[2])});
        result.different += diff > 3;
        for (UINT eye = 0; eye < 2; ++eye) {
            auto p = eye ? b : a;
            const unsigned luma = (p[0] + 2u*p[1] + p[2])/4;
            lo[eye] = std::min(lo[eye],luma);
            hi[eye] = std::max(hi[eye],luma);
        }
    }
    D3D12_RANGE written{};
    readback->Unmap(0,&written);
    result.leftRange = hi[0]-lo[0];
    result.rightRange = hi[1]-lo[1];
    return result;
}
}
