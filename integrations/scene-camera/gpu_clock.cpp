// SPDX-License-Identifier: GPL-3.0-or-later
#include "gpu_clock.hpp"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <system_error>

namespace flvr::timing {
namespace {
constexpr uint64_t billion = 1000000000;
constexpr uint64_t maxTime = (std::numeric_limits<uint64_t>::max)();

// Compute floor(remainder * billion / hz) without overflowing the product,
// including hypothetical timestamp frequencies above 18.4 GHz.
constexpr uint64_t fractional_ns(uint64_t remainder, uint64_t hz) {
    if (remainder <= maxTime / billion)
        return remainder * billion / hz;
    uint64_t quotient = 0, residue = 0;
    auto add = [&](uint64_t x) {
        if (residue >= hz - x) {
            residue -= hz - x;
            ++quotient;
        } else {
            residue += x;
        }
    };
    for (uint64_t bit = uint64_t{1} << 29; bit; bit >>= 1) {
        quotient *= 2;
        add(residue);
        if (billion & bit)
            add(remainder);
    }
    return quotient;
}
constexpr bool convert(uint64_t ticks, uint64_t hz, uint64_t& out) {
    if (!hz || ticks / hz > maxTime / billion)
        return false;
    const uint64_t whole = ticks / hz * billion;
    const uint64_t fraction = fractional_ns(ticks % hz, hz);
    if (fraction > maxTime - whole)
        return false;
    out = whole + fraction;
    return true;
}
static_assert([] {
    uint64_t ns{};
    return convert(maxTime, billion, ns) && ns == maxTime &&
           convert(maxTime - 1, maxTime, ns) && ns == billion - 1 &&
           convert(uint64_t{1} << 63, (uint64_t{1} << 63) | 1, ns) && ns == billion - 1 &&
           !convert((maxTime / billion) * 4 + 3, 4, ns) &&
           !convert(maxTime, 1, ns) && !convert(1, 0, ns);
}());
void check(HRESULT hr, const char* operation) {
    if (FAILED(hr))
        throw std::system_error(static_cast<int>(hr), std::system_category(), operation);
}
}

GpuClock::GpuClock(ID3D12CommandQueue* queue) {
    if (!queue || queue->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT)
        throw std::invalid_argument("Eye timestamp queries require a DIRECT queue");
    check(queue->GetTimestampFrequency(&frequency), "Eye queue timestamp frequency");
    if (!frequency)
        throw std::runtime_error("Eye queue timestamp frequency is zero");
    Microsoft::WRL::ComPtr<ID3D12Device> device;
    check(queue->GetDevice(IID_PPV_ARGS(&device)), "Eye timestamp device");
    auto mask = queue->GetDesc().NodeMask;
    D3D12_QUERY_HEAP_DESC q{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, slots * markers, mask};
    check(device->CreateQueryHeap(&q, IID_PPV_ARGS(&queries)), "Eye timestamp heap");
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    hp.CreationNodeMask = hp.VisibleNodeMask = mask ? mask : 1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = slots * markers * sizeof(uint64_t);
    desc.Height = 1;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    check(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST,
                                          nullptr, IID_PPV_ARGS(&readback)), "Eye timestamp readback");
    D3D12_RANGE range{0, static_cast<SIZE_T>(desc.Width)};
    void* address{};
    check(readback->Map(0, &range, &address), "Map eye timestamp readback");
    mapped = static_cast<const std::byte*>(address);
}

GpuClock::~GpuClock() noexcept {
    D3D12_RANGE noWrites{};
    readback->Unmap(0, &noWrites);
}

void GpuClock::mark(ID3D12GraphicsCommandList* list, unsigned slot, unsigned marker) noexcept {
    if (slot >= slots)
        return;
    auto& r = records[slot];
    if (!marker) {
        r = {};
        if (!list || list->GetType() != D3D12_COMMAND_LIST_TYPE_DIRECT)
            return;
        r.list = list;
    }
    if (!list || list != r.list || marker != r.next || marker >= markers) {
        r = {};
        return;
    }
    list->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * markers + marker);
    ++r.next;
}

void GpuClock::resolve(ID3D12GraphicsCommandList* list, unsigned slot) noexcept {
    if (slot >= slots)
        return;
    auto& r = records[slot];
    const bool complete = list && list == r.list && r.next == markers;
    r = {};
    if (!complete)
        return;
    const unsigned first = slot * markers;
    list->ResolveQueryData(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first, markers, readback.Get(),
                           sizeof(uint64_t) * first);
    r.resolved = true;
}

std::array<uint64_t, 5> GpuClock::read_ns(unsigned slot) noexcept {
    std::array<uint64_t, markers> ns{};
    if (slot >= slots || !records[slot].resolved)
        return {};
    std::memcpy(ns.data(), mapped + slot * sizeof(ns), sizeof(ns));
    if (!std::is_sorted(ns.begin(), ns.end()))
        return {};
    for (auto& timestamp : ns)
        if (!convert(timestamp, frequency, timestamp))
            return {};
    return ns;
}
}
