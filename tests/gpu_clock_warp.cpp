// SPDX-License-Identifier: GPL-3.0-or-later
// Windowless software WARP only. The fixture supplies all submission and fencing.
#include "../integrations/scene-camera/gpu_clock.hpp"
#include <dxgi1_4.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using Microsoft::WRL::ComPtr;
using Times = std::array<uint64_t, 5>;
void check(HRESULT hr, const char* operation) {
    if (FAILED(hr))
        throw std::runtime_error(std::format("{}: 0x{:08X}", operation, unsigned(hr)));
}
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
bool unavailable(HRESULT hr) {
    return hr == DXGI_ERROR_NOT_FOUND || hr == DXGI_ERROR_UNSUPPORTED || hr == E_NOTIMPL;
}
ComPtr<ID3D12Resource> buffer(ID3D12Device* d, D3D12_HEAP_TYPE type, UINT64 bytes) {
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = type;
    hp.CreationNodeMask = hp.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = 1;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> result;
    check(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &desc,
                                     type == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ
                                                                    : D3D12_RESOURCE_STATE_COPY_DEST,
                                     nullptr, IID_PPV_ARGS(&result)), "create fixture buffer");
    return result;
}
int run() {
    ComPtr<IDXGIFactory4> factory;
    check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "DXGI factory");
    ComPtr<IDXGIAdapter1> warp;
    auto hr = factory->EnumWarpAdapter(IID_PPV_ARGS(&warp));
    if (unavailable(hr))
        return 77;
    check(hr, "WARP enumeration");
    DXGI_ADAPTER_DESC1 adapter{};
    check(warp->GetDesc1(&adapter), "WARP description");
    require((adapter.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0, "WARP adapter missing software flag");
    ComPtr<ID3D12Device> device;
    hr = D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
    if (unavailable(hr))
        return 77;
    check(hr, "WARP device");
    const auto luid = device->GetAdapterLuid();
    require(luid.HighPart == adapter.AdapterLuid.HighPart && luid.LowPart == adapter.AdapterLuid.LowPart,
            "WARP device adapter mismatch");
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    check(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)), "WARP DIRECT queue");
    UINT64 frequency{};
    hr = queue->GetTimestampFrequency(&frequency);
    if (unavailable(hr))
        return 77;
    check(hr, "WARP timestamp frequency");
    require(frequency != 0, "WARP reported zero timestamp frequency");
    flvr::timing::GpuClock clock(queue.Get());
    require(clock.read_ns(0) == Times{} && clock.read_ns(3) == Times{}, "unrecorded or invalid slot returned data");

    constexpr unsigned count = 3;
    std::array<uint64_t, count * 2> bounds{};
    D3D12_QUERY_HEAP_DESC hd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, unsigned(bounds.size()), 0};
    ComPtr<ID3D12QueryHeap> reference;
    check(device->CreateQueryHeap(&hd, IID_PPV_ARGS(&reference)), "independent timestamp heap");
    auto boundaryReadback = buffer(device.Get(), D3D12_HEAP_TYPE_READBACK, sizeof(bounds));
    auto source = buffer(device.Get(), D3D12_HEAP_TYPE_UPLOAD, 256);
    auto destination = buffer(device.Get(), D3D12_HEAP_TYPE_READBACK, 256);
    void* memory{};
    D3D12_RANGE noAccess{};
    check(source->Map(0, &noAccess, &memory), "map fixture upload");
    std::memset(memory, 0x5a, 256);
    source->Unmap(0, nullptr);

    ComPtr<ID3D12CommandAllocator> allocator, discardedAllocator;
    ComPtr<ID3D12GraphicsCommandList> list, discarded;
    ComPtr<ID3D12Fence> fence;
    check(device->CreateCommandAllocator(qd.Type, IID_PPV_ARGS(&allocator)), "allocator");
    check(device->CreateCommandList(0, qd.Type, allocator.Get(), nullptr, IID_PPV_ARGS(&list)), "list");
    check(device->CreateCommandAllocator(qd.Type, IID_PPV_ARGS(&discardedAllocator)), "discarded allocator");
    check(device->CreateCommandList(0, qd.Type, discardedAllocator.Get(), nullptr, IID_PPV_ARGS(&discarded)),
          "discarded list");
    check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "fixture fence");
    uint64_t previous{};
    for (unsigned round = 0; round < 2; ++round) {
        if (round) {
            check(allocator->Reset(), "reuse allocator after fence");
            check(list->Reset(allocator.Get(), nullptr), "reuse list after fence");
        }
        for (unsigned order = 0; order < count; ++order) {
            const unsigned slot = (order + round) % count;
            // Incomplete lists must not resolve unissued queries or expose last round's results.
            clock.mark(discarded.Get(), slot, 0);
            clock.mark(discarded.Get(), slot, 3);
            clock.resolve(discarded.Get(), slot);
            require(clock.read_ns(slot) == Times{}, "incomplete slot retained an old result");
            list->EndQuery(reference.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 2 * slot);
            for (unsigned m = 0; m < Times{}.size(); ++m) {
                clock.mark(list.Get(), slot, m);
                if (m < 4)
                    list->CopyBufferRegion(destination.Get(), m * 64, source.Get(), m * 64, 64);
            }
            clock.resolve(list.Get(), slot);
            list->EndQuery(reference.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 2 * slot + 1);
        }
        list->ResolveQueryData(reference.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, unsigned(bounds.size()),
                               boundaryReadback.Get(), 0);
        check(list->Close(), "close fixture list");
        ID3D12CommandList* batch[]{list.Get()};
        queue->ExecuteCommandLists(1, batch);
        check(queue->Signal(fence.Get(), round + 1), "fixture fence signal");
        check(fence->SetEventOnCompletion(round + 1, nullptr), "fixture fence completion");
        check(device->GetDeviceRemovedReason(), "WARP device health");
        D3D12_RANGE readRange{0, sizeof(bounds)};
        check(boundaryReadback->Map(0, &readRange, &memory), "read independent ticks");
        std::memcpy(bounds.data(), memory, sizeof(bounds));
        boundaryReadback->Unmap(0, &noAccess);
        // Use an independent floating-point conversion for the bracket. Allow its own
        // rounding and the clock's truncation to integer nanoseconds.
        for (unsigned order = 0; order < count; ++order) {
            const auto slot = (order + round) % count;
            const auto times = clock.read_ns(slot);
            const long double lo = static_cast<long double>(bounds[2 * slot]) * 1.e9L / frequency;
            const long double hi = static_cast<long double>(bounds[2 * slot + 1]) * 1.e9L / frequency;
            const auto tolerance = 2.L + 4 * std::numeric_limits<long double>::epsilon() * hi;
            require(bounds[2 * slot] <= bounds[2 * slot + 1], "independent WARP timestamps went backwards");
            require(times[0] && std::is_sorted(times.begin(), times.end()), "invalid or non-monotonic GPU markers");
            require(times.front() >= previous, "slot time went backwards across submissions");
            require(static_cast<long double>(times.front()) >= lo - tolerance &&
                    static_cast<long double>(times.back()) <= hi + tolerance, "timestamps outside independent absolute-ns bracket");
            previous = times.back();
            std::cout << std::format("round={} slot={} firstNs={} lastNs={}\n", round, slot, times.front(), times.back());
        }
    }
    check(discarded->Close(), "close discarded list without submitting it");
    D3D12_RANGE copyRange{0, 256};
    check(destination->Map(0, &copyRange, &memory), "check queue work");
    const auto* bytes = static_cast<const uint8_t*>(memory);
    const bool workRan = std::all_of(bytes, bytes + 256, [](uint8_t b) { return b == 0x5a; });
    destination->Unmap(0, &noAccess);
    require(workRan, "fixture copy between GPU markers did not complete");
    std::cout << std::format("Verified three reusable timestamp slots on software WARP ({} Hz).\n", frequency);
    return 0;
}
}
int main() {
    try {
        auto code = run();
        if (code == 77)
            std::cout << "SKIP: software WARP or its D3D12 timestamp capability is unavailable.\n";
        return code;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
