// SPDX-License-Identifier: GPL-3.0-or-later
#include "menu.hpp"
#include <array>
#include <atomic>
#include <utility>

namespace flvr::oxr {
namespace detail {
// NVIDIA Streamline Programming Guide, section 5.3. Only E_NOINTERFACE
// identifies an ordinary, unwrapped object. Other failures must stay failures.
HRESULT menu_native_interface(IUnknown* published, REFIID iid, void** out) noexcept {
    if (!out) return E_POINTER;
    *out = nullptr;
    if (!published) return E_POINTER;
    constexpr GUID baseId{0xadec44e2,0x61f0,0x45c3,{0xad,0x9f,0x1b,0x37,0x37,0x92,0x84,0xff}};
    Microsoft::WRL::ComPtr<IUnknown> base;
    const auto hr = published->QueryInterface(baseId, reinterpret_cast<void**>(base.GetAddressOf()));
    if (hr == E_NOINTERFACE) return published->QueryInterface(iid, out);
    if (FAILED(hr)) return hr;
    return base ? base->QueryInterface(iid, out) : E_UNEXPECTED;
}
}
namespace {
using Microsoft::WRL::ComPtr;
template<class T> ComPtr<T> native(IUnknown* published) {
    ComPtr<T> result;
    if (FAILED(detail::menu_native_interface(published, IID_PPV_ARGS(&result)))) return {};
    return result;
}
template<class T> ComPtr<ID3D12Device> native_device(T* object) {
    ComPtr<ID3D12Device> published;
    if (!object || FAILED(object->GetDevice(IID_PPV_ARGS(&published)))) return {};
    return native<ID3D12Device>(published.Get());
}
bool same_device(ID3D12Device* a, ID3D12Device* b) {
    ComPtr<IUnknown> ai, bi;
    return a && b && SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(&ai))) &&
           SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(&bi))) && ai.Get() == bi.Get();
}

D3D12_RESOURCE_BARRIER transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from,
                                  D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    return b;
}

struct Slot {
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12Resource> image;
    std::uint64_t lastFence{}, serial{};
    bool available{};
    std::atomic_bool poisoned{};

    bool idle() const {
        if (poisoned.load()) return false;
        const auto value = fence->GetCompletedValue();
        return value != UINT64_MAX && value >= lastFence;
    }
    bool init(ID3D12CommandQueue* q, ID3D12Device* d) {
        queue = q; device = d;
        return SUCCEEDED(d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) &&
               SUCCEEDED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) &&
               SUCCEEDED(d->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                                               IID_PPV_ARGS(&list))) && SUCCEEDED(list->Close());
    }
    // All ordinary offer/take/reset calls only poll. The final owner drains
    // outstanding work when the queue itself has already been destroyed.
    ~Slot() {
        if (!lastFence || idle() || FAILED(device->GetDeviceRemovedReason())) return;
        const auto final = lastFence + 1;
        if (SUCCEEDED(queue->Signal(fence.Get(), final)) &&
            SUCCEEDED(fence->SetEventOnCompletion(final, nullptr))) return;
        if (FAILED(device->GetDeviceRemovedReason())) return;
        // A live device refused both the original completion proof and the
        // shutdown proof. The submitted command list may still use these.
        image.Detach(); list.Detach(); allocator.Detach(); fence.Detach(); queue.Detach();
    }
    bool copy(ID3D12Resource* source, D3D12_RESOURCE_DESC desc, std::uint64_t sequence) {
        if (!image || image->GetDesc().Width != desc.Width || image->GetDesc().Height != desc.Height ||
            image->GetDesc().Format != desc.Format) {
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = D3D12_HEAP_TYPE_DEFAULT;
            heap.CreationNodeMask = heap.VisibleNodeMask = 1;
            desc.Flags = D3D12_RESOURCE_FLAG_NONE;
            desc.Alignment = 0;
            ComPtr<ID3D12Resource> result;
            if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                     D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&result)))) return false;
            image = std::move(result);
        }
        if (FAILED(allocator->Reset()) || FAILED(list->Reset(allocator.Get(), nullptr))) return false;
        D3D12_RESOURCE_BARRIER changes[]{transition(source, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE),
            transition(image.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST)};
        list->ResourceBarrier(2, changes);
        list->CopyResource(image.Get(), source);
        for (auto& change : changes) std::swap(change.Transition.StateBefore, change.Transition.StateAfter);
        list->ResourceBarrier(2, changes);
        if (FAILED(list->Close())) return false;
        ID3D12CommandList* cmd = list.Get();
        queue->ExecuteCommandLists(1, &cmd);
        if (FAILED(queue->Signal(fence.Get(), ++lastFence))) { poisoned.store(true); return false; }
        serial = sequence;
        available = true;
        return true;
    }
};

struct ConsumerLease {
    std::shared_ptr<Slot> slot;
    std::uint64_t releaseFence{};
    ~ConsumerLease() {
        // Ordered after the consumer's command lists on this exact queue.
        if (FAILED(slot->queue->Signal(slot->fence.Get(), releaseFence))) slot->poisoned.store(true);
    }
};
}

struct MenuQueue::Impl {
    std::array<std::shared_ptr<Slot>, 3> slots;
    ComPtr<ID3D12CommandQueue> bound;
    IDXGISwapChain3* swapIdentity{}; // observation only; do not retain swapchain buffers across resize
    HWND window{};
    DXGI_SCALING scaling{DXGI_SCALING_STRETCH};
    UINT64 width{}, last{};
    UINT height{};
    DXGI_FORMAT format{DXGI_FORMAT_UNKNOWN};

    void discard() { for (auto& item : slots) if (item) item->available = false; }
    MenuImage take(bool ordered,std::uint64_t minimumSerial);
};

MenuQueue::MenuQueue() : impl(std::make_unique<Impl>()) {}
MenuQueue::~MenuQueue() = default;

void MenuQueue::reset() {
    impl->discard();
    impl->bound.Reset();
    impl->swapIdentity = nullptr;
    impl->last = 0;
}

bool MenuQueue::offer(ID3D12CommandQueue* publishedQueue, IDXGISwapChain3* swap, std::uint64_t serial) {
    if (!publishedQueue || !swap || !serial || serial <= impl->last) return false;
    const auto queue = native<ID3D12CommandQueue>(publishedQueue);
    auto* q = queue.Get();
    if (!q || (impl->bound && impl->bound.Get() != q)) return false;
    const auto qd = q->GetDesc();
    if (qd.Type != D3D12_COMMAND_LIST_TYPE_DIRECT || qd.NodeMask > 1) return false;
    DXGI_SWAP_CHAIN_DESC1 sd{};
    if (FAILED(swap->GetDesc1(&sd)) || !sd.Width || !sd.Height || sd.SampleDesc.Count != 1 ||
        (sd.Format != DXGI_FORMAT_R8G8B8A8_UNORM && sd.Format != DXGI_FORMAT_B8G8R8A8_UNORM)) return false;
    const auto device = native_device(q);
    if (!same_device(device.Get(), native_device(swap).Get()) || FAILED(device->GetDeviceRemovedReason())) return false;
    // Select the current image from the same published swapchain passed by
    // the SDK. Only native resources may be recorded on the native queue.
    const auto index = swap->GetCurrentBackBufferIndex();
    ComPtr<ID3D12Resource> publishedBack;
    if (index >= sd.BufferCount || FAILED(swap->GetBuffer(index, IID_PPV_ARGS(&publishedBack)))) return false;
    const auto back = native<ID3D12Resource>(publishedBack.Get());
    if (!back || !same_device(device.Get(), native_device(back.Get()).Get())) return false;
    const auto desc = back->GetDesc();
    if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || desc.Width != sd.Width || desc.Height != sd.Height ||
        desc.Format != sd.Format || desc.DepthOrArraySize != 1 || desc.MipLevels != 1 ||
        desc.SampleDesc.Count != 1 || desc.SampleDesc.Quality != 0) return false;

    if (impl->swapIdentity != swap || desc.Width != impl->width || desc.Height != impl->height || desc.Format != impl->format) {
        impl->discard();
        impl->swapIdentity = swap; impl->width = desc.Width; impl->height = desc.Height; impl->format = desc.Format;
        impl->window=nullptr;
        swap->GetHwnd(&impl->window);
        impl->scaling=sd.Scaling;
    }
    std::shared_ptr<Slot>* chosen{};
    unsigned readyImages{};
    for (auto& slot : impl->slots) {
        if (slot && !slot->idle()) continue;
        if (!slot || !slot->available) { chosen = &slot; break; }
        ++readyImages;
        if (!chosen || slot->serial < (*chosen)->serial) chosen = &slot;
    }
    // Preserve the one immediately usable image when the other slots are
    // leased or are still being copied. A fast producer must not starve take().
    if (!chosen || (*chosen && (*chosen)->available && readyImages < 2)) return false;
    if (!*chosen || (*chosen)->queue.Get() != q) {
        auto replacement = std::make_shared<Slot>();
        if (!replacement->init(q,device.Get())) return false;
        *chosen = std::move(replacement);
    }
    auto& slot = **chosen;
    slot.available = false;
    if (!slot.copy(back.Get(), desc, serial)) return false;
    impl->bound = q;
    impl->last = serial;
    return true;
}

MenuImage MenuQueue::take() {return impl->take(false,0);}

MenuImage MenuQueue::take_on(ID3D12CommandQueue* exactQueue,std::uint64_t minimumSerial) {
    if (!exactQueue || exactQueue!=impl->bound.Get()) return {};
    return impl->take(true,minimumSerial);
}

MenuImage MenuQueue::Impl::take(bool ordered,std::uint64_t minimumSerial) {
    std::shared_ptr<Slot> latest;
    for (const auto& slot : slots) {
        if (!slot || !slot->available) continue;
        if (slot->serial<minimumSerial) {slot->available=false;continue;}
        if (slot->poisoned.load() || slot->queue.Get()!=bound.Get()) continue;
        const auto completed=slot->fence->GetCompletedValue();
        if (completed==UINT64_MAX || (!ordered && completed<slot->lastFence)) continue;
        if (!latest || latest->serial<slot->serial) latest=slot;
    }
    if (!latest) return {};
    // The copy and its signal are already submitted. A later blit on
    // that queue observes COMMON after the copy. Reserve the following
    // value now so offer() cannot recycle a slot before the blit retires.
    auto owner = std::make_shared<ConsumerLease>();
    owner->slot = latest;
    owner->releaseFence = ++latest->lastFence;
    for (auto& slot : slots) if (slot && slot->serial <= latest->serial) slot->available = false;
    return {latest->image, latest->serial, std::move(owner),window,scaling};
}
}
