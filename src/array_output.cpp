#include "array_output.hpp"
#include <stdexcept>
#include <system_error>

namespace flvr {
static void require(HRESULT hr, const char* step) {
    if (FAILED(hr)) throw std::system_error(static_cast<int>(hr), std::system_category(), step);
}

static DXGI_FORMAT eye_format(DXGI_FORMAT f) {
    switch (f) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return f;
    default: throw std::runtime_error("Unsupported stereo array color format");
    }
}

static void transition(ID3D12GraphicsCommandList* list, ID3D12Resource* image, UINT subresource,
                       D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    if (before == after) return;
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {image, subresource, before, after};
    list->ResourceBarrier(1, &barrier);
}

ArrayOutput::ArrayOutput(ID3D12CommandQueue* input) : queue(input) {
    if (!input || input->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT)
        throw std::runtime_error("Expected the game's DIRECT queue");
    require(queue->GetDevice(IID_PPV_ARGS(&device)), "get array device");
    require(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "create array fence");
    for (auto& slot : slots) {
        require(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&slot.allocator)), "create allocator");
        require(device->CreateCommandList(queue->GetDesc().NodeMask, D3D12_COMMAND_LIST_TYPE_DIRECT, slot.allocator.Get(),
                                          nullptr, IID_PPV_ARGS(&slot.list)), "create array list");
        require(slot.list->Close(), "close array list");
    }
}

static D3D12_BARRIER_ACCESS layout_access(D3D12_BARRIER_LAYOUT layout) {
    switch (layout) {
    case D3D12_BARRIER_LAYOUT_COMMON: return D3D12_BARRIER_ACCESS_COMMON;
    case D3D12_BARRIER_LAYOUT_RENDER_TARGET: return D3D12_BARRIER_ACCESS_RENDER_TARGET;
    case D3D12_BARRIER_LAYOUT_SHADER_RESOURCE: return D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
    case D3D12_BARRIER_LAYOUT_COPY_SOURCE: return D3D12_BARRIER_ACCESS_COPY_SOURCE;
    default: throw std::runtime_error("Unsupported source layout for stereo copy");
    }
}

static void layout_transition(ID3D12GraphicsCommandList7* list, ID3D12Resource* image, UINT subresource,
                              D3D12_BARRIER_LAYOUT before, D3D12_BARRIER_LAYOUT after) {
    if (before == after) return;
    D3D12_TEXTURE_BARRIER barrier{};
    barrier.SyncBefore = before == D3D12_BARRIER_LAYOUT_COPY_SOURCE ? D3D12_BARRIER_SYNC_COPY : D3D12_BARRIER_SYNC_ALL;
    barrier.SyncAfter = after == D3D12_BARRIER_LAYOUT_COPY_SOURCE ? D3D12_BARRIER_SYNC_COPY : D3D12_BARRIER_SYNC_ALL;
    barrier.AccessBefore = layout_access(before);
    barrier.AccessAfter = layout_access(after);
    barrier.LayoutBefore = before;
    barrier.LayoutAfter = after;
    barrier.pResource = image;
    // NumMipLevels = 0 selects the single subresource index.
    barrier.Subresources.IndexOrFirstMipLevel = subresource;
    D3D12_BARRIER_GROUP group{};
    group.Type = D3D12_BARRIER_TYPE_TEXTURE;
    group.NumBarriers = 1;
    group.pTextureBarriers = &barrier;
    list->Barrier(1, &group);
}

StereoPair ArrayOutput::copy(ID3D12Resource* array, D3D12_RESOURCE_STATES state, uint64_t tick) {
    return copy_impl(array, state, nullptr, tick);
}

StereoPair ArrayOutput::copy_layout(ID3D12Resource* array, D3D12_BARRIER_LAYOUT layout, uint64_t tick) {
    (void)layout_access(layout);
    return copy_impl(array, D3D12_RESOURCE_STATE_COMMON, &layout, tick);
}

StereoPair ArrayOutput::copy_impl(ID3D12Resource* array, D3D12_RESOURCE_STATES sourceState,
                                  const D3D12_BARRIER_LAYOUT* layout, uint64_t tick) {
    if (pending) throw std::runtime_error("Finish the previous eye submission before copying again");
    if (!array) throw std::runtime_error("Missing stereo array");
    const auto src = array->GetDesc();
    if (src.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || src.DepthOrArraySize != 2 || src.SampleDesc.Count != 1)
        throw std::runtime_error("Expected a two-slice non-MSAA engine eye array");
    Ptr<ID3D12Device> sourceDevice;
    require(array->GetDevice(IID_PPV_ARGS(&sourceDevice)), "get source device");
    if (sourceDevice.Get() != device.Get()) throw std::runtime_error("Stereo array belongs to another device");
    const auto format = eye_format(src.Format);
    auto& slot = slots[index];
    if (slot.fenceValue > fence->GetCompletedValue())
        require(fence->SetEventOnCompletion(slot.fenceValue, nullptr), "wait for array slot");
    for (auto& eye : slot.eyes) {
        if (eye) {
            auto d = eye->GetDesc();
            if (d.Width != src.Width || d.Height != src.Height || d.Format != format)
                throw std::runtime_error("Stereo dimensions changed; recreate the output session");
        } else {
            D3D12_RESOURCE_DESC d = src;
            d.DepthOrArraySize = d.MipLevels = 1;
            d.Format = format;
            d.Flags = D3D12_RESOURCE_FLAG_NONE;
            d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
            d.Alignment = 0;
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = D3D12_HEAP_TYPE_DEFAULT;
            heap.CreationNodeMask = heap.VisibleNodeMask = queue->GetDesc().NodeMask;
            if (!heap.CreationNodeMask) heap.CreationNodeMask = heap.VisibleNodeMask = 1;
            require(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&eye)), "allocate eye texture");
        }
    }
    slot.source = array;
    Ptr<ID3D12GraphicsCommandList7> enhanced;
    if (layout) require(slot.list.As(&enhanced), "query enhanced texture barriers");
    require(slot.allocator->Reset(), "reset array allocator");
    require(slot.list->Reset(slot.allocator.Get(), nullptr), "reset array list");
    for (UINT eye = 0; eye < 2; ++eye) {
        const UINT subresource = eye * src.MipLevels;
        auto* dest = slot.eyes[eye].Get();
        if (layout) layout_transition(enhanced.Get(), array, subresource, *layout, D3D12_BARRIER_LAYOUT_COPY_SOURCE);
        else transition(slot.list.Get(), array, subresource, sourceState, D3D12_RESOURCE_STATE_COPY_SOURCE);
        transition(slot.list.Get(), dest, 0, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_TEXTURE_COPY_LOCATION from{}, to{};
        from.pResource = array;
        from.Type = to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        from.SubresourceIndex = subresource;
        to.pResource = dest;
        slot.list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        transition(slot.list.Get(), dest, 0, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        if (layout) layout_transition(enhanced.Get(), array, subresource, D3D12_BARRIER_LAYOUT_COPY_SOURCE, *layout);
        else transition(slot.list.Get(), array, subresource, D3D12_RESOURCE_STATE_COPY_SOURCE, sourceState);
    }
    require(slot.list->Close(), "finish array copy list");
    ID3D12CommandList* lists[] = {slot.list.Get()};
    queue->ExecuteCommandLists(1, lists);
    pending = true;
    return {{slot.eyes[0].Get(), tick}, {slot.eyes[1].Get(), tick}};
}

void ArrayOutput::finish() {
    if (!pending) return;
    require(queue->Signal(fence.Get(), ++serial), "fence stereo submission");
    slots[index].fenceValue = serial;
    index = (index + 1) % slots.size();
    pending = false;
}

ArrayOutput::~ArrayOutput() {
    try {
        finish();
        if (serial > fence->GetCompletedValue()) fence->SetEventOnCompletion(serial, nullptr);
    } catch (...) {
        // Device removal is terminal. Destructors still release all COM references.
    }
}
}
