// SPDX-License-Identifier: GPL-3.0-or-later
#include "screen_meter.hpp"
#include "native_queue.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <format>
#include <mutex>
#include <stdexcept>
#include <utility>

using Microsoft::WRL::ComPtr;
namespace flvr::screen {
namespace {
void ok(HRESULT hr, const char* operation) {
    if (FAILED(hr))
        throw std::runtime_error(std::format("{} failed (0x{:08X})", operation, static_cast<unsigned>(hr)));
}
template <class T> ComPtr<T> native(IUnknown* ptr) {
    if (!ptr)
        throw std::invalid_argument("Missing graphics interface");
    constexpr GUID baseId{0xadec44e2, 0x61f0, 0x45c3, {0xad, 0x9f, 0x1b, 0x37, 0x37, 0x92, 0x84, 0xff}};
    ComPtr<IUnknown> base;
    const auto hr = ptr->QueryInterface(baseId, reinterpret_cast<void**>(base.GetAddressOf()));
    ComPtr<T> result;
    if (hr == E_NOINTERFACE)
        ok(ptr->QueryInterface(IID_PPV_ARGS(&result)), "native QueryInterface");
    else {
        ok(hr, "retrieve Streamline base");
        if (!base)
            throw std::runtime_error("Missing native base");
        ok(base.As(&result), "native cast");
    }
    return result;
}
bool same(IUnknown* a, IUnknown* b) {
    ComPtr<IUnknown> x, y;
    ok(a->QueryInterface(IID_PPV_ARGS(&x)), "first COM identity");
    ok(b->QueryInterface(IID_PPV_ARGS(&y)), "second COM identity");
    return x.Get() == y.Get();
}
template <class T> ComPtr<ID3D12Device> device_of(T* x) {
    ComPtr<ID3D12Device> d;
    ok(x->GetDevice(IID_PPV_ARGS(&d)), "GetDevice");
    return native<ID3D12Device>(d.Get());
}
constexpr char shader[] = R"(
Texture2D<float4> source : register(t0);
RWTexture2D<float4> outputThumb : register(u0);
cbuffer ColorTable : register(b0) { float4 table[64]; };
// A group's integer coverage weights are exact even when image and grid sizes are not multiples.
float linear8(float encoded) { uint n=(uint)round(saturate(encoded)*255);return table[n>>2][n&3]; }
groupshared float3 parts[64];
[numthreads(8,8,1)]
void cs(uint3 bin:SV_GroupID, uint3 local:SV_GroupThreadID,uint lane:SV_GroupIndex) {
    uint w,h;source.GetDimensions(w,h);
    uint2 unit=uint2(96,64), extent=uint2(w,h);
    uint2 a=bin.xy*extent, b=a+extent;
    uint2 first=a/unit, end=(b+unit-1)/unit;
    float3 sum=0;
    for(uint y=first.y+local.y;y<end.y;y+=8){
        uint wy=min(b.y,(y+1)*unit.y)-max(a.y,y*unit.y);
        for(uint x=first.x+local.x;x<end.x;x+=8){
            uint wx=min(b.x,(x+1)*unit.x)-max(a.x,x*unit.x);
            float3 c=source.Load(int3(x,y,0)).rgb;
            sum+=float(wx*wy)*float3(linear8(c.r),linear8(c.g),linear8(c.b));
        }
    }
    parts[lane]=sum;GroupMemoryBarrierWithGroupSync();
    [unroll] for(uint step=32;step;step>>=1){
        if(lane<step)parts[lane]+=parts[lane+step];
        GroupMemoryBarrierWithGroupSync();
    }
    if(lane==0)outputThumb[bin.xy]=float4(parts[0]/(float(w)*float(h)),1);
}
)";
D3D12_RESOURCE_BARRIER transition(ID3D12Resource* image, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {image, 0, from, to};
    return b;
}
D3D12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE type) {
    D3D12_HEAP_PROPERTIES p{};
    p.Type = type;
    p.CreationNodeMask = p.VisibleNodeMask = 1;
    return p;
}
UINT64 completed(ID3D12Fence* fence) {
    const auto n = fence->GetCompletedValue();
    if (n == UINT64_MAX)
        throw std::runtime_error("D3D12 device removed");
    return n;
}
void signal(ID3D12CommandQueue* queue, ID3D12Fence* fence, UINT64& timeline) {
    const auto next = timeline + 1;
    if (next == UINT64_MAX)
        throw std::overflow_error("Screen meter fence timeline exhausted");
    ok(queue->Signal(fence, next), "screen meter queue signal");
    timeline = next;
}
void wait_for(ID3D12Fence* fence, UINT64 value) {
    if (completed(fence) < value)
        ok(fence->SetEventOnCompletion(value, nullptr), "screen meter shutdown fence");
}
bool valid_format(DXGI_FORMAT f) { return f == DXGI_FORMAT_R8G8B8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM; }
} // namespace
struct Meter::Impl {
    enum class State { free, published, acquired, retired };
    struct Slot {
        State state{};
        Stamp stamp{};
        UINT64 produced{}, consumed{};
        ComPtr<ID3D12Resource> thumbnail;
        ComPtr<ID3D12DescriptorHeap> descriptors;
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList> list;
    };
    std::mutex lock;
    ComPtr<ID3D12CommandQueue> producer, consumer;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pso;
    ComPtr<ID3D12Resource> lut;
    ComPtr<ID3D12Fence> ready, done;
    std::array<Slot, slot_count> slots;
    Stamp latest{};
    UINT64 written{}, read{};
    unsigned next{};
    bool fault{};
    std::atomic_bool closing{};
    bool producerNeedsFence{}, consumerNeedsFence{};
    std::array<bool, 2> loadSupport{};
    bool has_lease() const {
        return std::any_of(slots.begin(), slots.end(),
                           [](const Slot& slot) { return slot.state == State::acquired; });
    }
    void seal_queues() {
        // Recover a submission for which Execute succeeded but its following Signal failed.
        if (producerNeedsFence) {
            signal(producer.Get(), ready.Get(), written);
            producerNeedsFence = false;
        }
        if (consumerNeedsFence) {
            signal(consumer.Get(), done.Get(), read);
            consumerNeedsFence = false;
        }
    }
    Impl(ID3D12CommandQueue* a, ID3D12CommandQueue* b)
        : producer(flvr::gpu::native_direct_queue(a)), consumer(flvr::gpu::native_direct_queue(b)),
          device(device_of(producer.Get())) {
        if (producer->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT ||
            consumer->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT ||
            !same(device.Get(), device_of(consumer.Get()).Get()))
            throw std::invalid_argument("Two DIRECT queues on the same native device required");
        D3D12_FEATURE_DATA_FORMAT_SUPPORT ft{DXGI_FORMAT_R16G16B16A16_FLOAT};
        ok(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &ft, sizeof(ft)), "FP16 format support");
        if (!(ft.Support2 & D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE))
            throw std::runtime_error("FP16 UAV stores unavailable");
        for (auto fmt : {DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM}) {
            D3D12_FEATURE_DATA_FORMAT_SUPPORT caps{fmt};
            loadSupport[fmt == DXGI_FORMAT_B8G8R8A8_UNORM] =
                SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &caps, sizeof(caps))) &&
                (caps.Support1 & D3D12_FORMAT_SUPPORT1_SHADER_LOAD) != 0;
        }
        ok(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&ready)), "producer fence");
        ok(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&done)), "consumer fence");
        make_pipeline();
        make_lut();
        for (auto& s : slots)
            make_slot(s);
    }
    void make_pipeline() {
        D3D12_DESCRIPTOR_RANGE ranges[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0},
                                         {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, 1}};
        D3D12_ROOT_PARAMETER p[2]{};
        p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p[0].DescriptorTable = {2, ranges};
        p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        p[1].Descriptor = {0, 0};
        D3D12_ROOT_SIGNATURE_DESC desc{2, p, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> signature;
        ok(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, nullptr), "serialize root");
        ok(device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                       IID_PPV_ARGS(&root)),
           "root signature");
        static const auto cs = [] {
            ComPtr<ID3DBlob> code, err;
            const HRESULT hr =
                D3DCompile(shader, sizeof(shader) - 1, nullptr, nullptr, nullptr, "cs", "cs_5_0",
                           D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
            if (FAILED(hr) && err)
                throw std::runtime_error(static_cast<const char*>(err->GetBufferPointer()));
            ok(hr, "compile metering shader");
            return code;
        }();
        D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
        d.pRootSignature = root.Get();
        d.CS = {cs->GetBufferPointer(), cs->GetBufferSize()};
        ok(device->CreateComputePipelineState(&d, IID_PPV_ARGS(&pso)), "screen metering PSO");
    }
    void make_lut() {
        const auto hp = heap(D3D12_HEAP_TYPE_UPLOAD);
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = 256 * sizeof(float);
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ok(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                           nullptr, IID_PPV_ARGS(&lut)),
           "sRGB LUT");
        D3D12_RANGE noRead{};
        float* values{};
        ok(lut->Map(0, &noRead, reinterpret_cast<void**>(&values)), "map LUT");
        for (unsigned i = 0; i < 256; ++i) {
            const double x = i / 255.;
            values[i] = static_cast<float>(x <= .04045 ? x / 12.92 : std::pow((x + .055) / 1.055, 2.4));
        }
        lut->Unmap(0, nullptr);
    }
    void make_slot(Slot& s) {
        const auto hp = heap(D3D12_HEAP_TYPE_DEFAULT);
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = width;
        d.Height = height;
        d.DepthOrArraySize = 1;
        d.MipLevels = 1;
        d.SampleDesc.Count = 1;
        d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        ok(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                           IID_PPV_ARGS(&s.thumbnail)),
           "thumbnail");
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = 2;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        ok(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&s.descriptors)), "thumbnail descriptor heap");
        auto uav = s.descriptors->GetCPUDescriptorHandleForHeapStart();
        uav.ptr += device->GetDescriptorHandleIncrementSize(hd.Type);
        device->CreateUnorderedAccessView(s.thumbnail.Get(), nullptr, nullptr, uav);
        ok(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&s.allocator)),
           "producer allocator");
        ok(device->CreateCommandList(producer->GetDesc().NodeMask, D3D12_COMMAND_LIST_TYPE_DIRECT, s.allocator.Get(),
                                     nullptr, IID_PPV_ARGS(&s.list)),
           "producer list");
        ok(s.list->Close(), "close initial list");
    }
    void record(Slot& s, ID3D12Resource* back) {
        ok(s.allocator->Reset(), "reset producer allocator");
        ok(s.list->Reset(s.allocator.Get(), pso.Get()), "reset producer list");
        auto* cmd = s.list.Get();
        device->CreateShaderResourceView(back, nullptr, s.descriptors->GetCPUDescriptorHandleForHeapStart());
        D3D12_RESOURCE_BARRIER bars[]{
            transition(back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE),
            transition(s.thumbnail.Get(), D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS)};
        cmd->ResourceBarrier(2, bars);
        ID3D12DescriptorHeap* heaps[]{s.descriptors.Get()};
        cmd->SetDescriptorHeaps(1, heaps);
        cmd->SetComputeRootSignature(root.Get());
        cmd->SetComputeRootDescriptorTable(0, s.descriptors->GetGPUDescriptorHandleForHeapStart());
        cmd->SetComputeRootConstantBufferView(1, lut->GetGPUVirtualAddress());
        cmd->Dispatch(width, height, 1);
        for (auto& bar : bars)
            std::swap(bar.Transition.StateBefore, bar.Transition.StateAfter);
        cmd->ResourceBarrier(2, bars);
        ok(cmd->Close(), "close thumbnail list");
        // CPU already observed this retirement before allocator/descriptor reuse. Also encode
        // the reciprocal GPU queue dependency; it always targets an already completed signal.
        if (s.consumed)
            ok(producer->Wait(done.Get(), s.consumed), "producer observes prior consumer retirement");
        ID3D12CommandList* lists[]{cmd};
        producerNeedsFence = true;
        producer->ExecuteCommandLists(1, lists);
        signal(producer.Get(), ready.Get(), written);
        producerNeedsFence = false;
        s.produced = written;
    }
};
Meter::Meter(ID3D12CommandQueue* p, ID3D12CommandQueue* c) : impl_(std::make_unique<Impl>(p, c)) {}
Meter::~Meter() noexcept {
    try {
        auto& m = *impl_;
        if (FAILED(m.device->GetDeviceRemovedReason()))
            return;
        // At destruction the owner has stopped every producer/consumer and submitted or
        // abandoned all outstanding lists. A surviving lease therefore needs only a tail marker.
        if (m.has_lease())
            m.consumerNeedsFence = true;
        m.seal_queues();
        wait_for(m.ready.Get(), m.written);
        wait_for(m.done.Get(), m.read);
    } catch (...) {
        // A removed device has no remaining executable GPU work. Otherwise a failing
        // shutdown fence cannot establish completion; keep outstanding objects alive.
        if (SUCCEEDED(impl_->device->GetDeviceRemovedReason()))
            (void)impl_.release();
    }
}
bool Meter::publish(IDXGISwapChain3* swap, ID3D12CommandQueue* currentQueue, Stamp stamp, bool sdrVerified) {
    if (!swap || !currentQueue || !sdrVerified || !stamp.generation || !stamp.epoch || !stamp.present)
        return false;
    auto& m = *impl_;
    std::unique_lock g(m.lock, std::try_to_lock);
    if (!g || m.fault || m.closing)
        return false;
    if (stamp.generation < m.latest.generation || stamp.present <= m.latest.present ||
        (stamp.generation == m.latest.generation && stamp.epoch <= m.latest.epoch))
        return false;
    const UINT64 ready = completed(m.ready.Get()), done = completed(m.done.Get());
    auto* slot = static_cast<Impl::Slot*>(nullptr);
    unsigned index{};
    for (unsigned i = 0; i < m.slots.size(); ++i) {
        index = (m.next + i) % slot_count;
        auto& s = m.slots[index];
        if ((s.state == Impl::State::free || s.state == Impl::State::retired) && s.produced <= ready &&
            s.consumed <= done) {
            slot = &s;
            break;
        }
    }
    if (!slot || !same(flvr::gpu::native_direct_queue(currentQueue).Get(), m.producer.Get()))
        return false;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    ok(swap->GetDesc1(&desc), "swap description");
    if (!desc.Width || !desc.Height || desc.Width > 16384 || desc.Height > 16384 || !valid_format(desc.Format) ||
        desc.SampleDesc.Count != 1 || !(desc.BufferUsage & DXGI_USAGE_SHADER_INPUT) ||
        (desc.Flags & (DXGI_SWAP_CHAIN_FLAG_RESTRICTED_CONTENT | DXGI_SWAP_CHAIN_FLAG_HW_PROTECTED |
                       DXGI_SWAP_CHAIN_FLAG_DISPLAY_ONLY)))
        return false;
    const UINT i = swap->GetCurrentBackBufferIndex();
    if (i >= desc.BufferCount)
        return false;
    ComPtr<ID3D12Resource> published;
    ok(swap->GetBuffer(i, IID_PPV_ARGS(&published)), "current backbuffer");
    auto back = native<ID3D12Resource>(published.Get());
    const auto d = back->GetDesc();
    if (!same(device_of(back.Get()).Get(), m.device.Get()) || !same(device_of(swap).Get(), m.device.Get()) ||
        d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Format != desc.Format || d.Width != desc.Width ||
        d.Height != desc.Height || d.DepthOrArraySize != 1 || d.MipLevels != 1 || d.SampleDesc.Count != 1 ||
        (d.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) || i != swap->GetCurrentBackBufferIndex())
        return false;
    if (!m.loadSupport[d.Format == DXGI_FORMAT_B8G8R8A8_UNORM])
        return false;
    try {
        m.record(*slot, back.Get());
    } catch (...) {
        m.fault = true;
        throw;
    }
    slot->stamp = stamp;
    slot->state = Impl::State::published;
    m.latest = stamp;
    m.next = (index + 1) % slot_count;
    return true;
}
bool Meter::acquire(Stamp exact, Lease& out, Acquire mode) {
    auto& m = *impl_;
    std::unique_lock g(m.lock, std::try_to_lock);
    if (!g || m.fault || m.closing || out.owner_)
        return false;
    const auto n = completed(m.ready.Get());
    for (unsigned i = 0; i < m.slots.size(); ++i) {
        auto& s = m.slots[i];
        if (s.state != Impl::State::published || s.stamp != exact)
            continue;
        if (s.produced > n && mode == Acquire::only_if_ready)
            return false;
        // Even the already-ready path explicitly orders this resource on the consumer queue.
        try {
            ok(m.consumer->Wait(m.ready.Get(), s.produced), "consumer wait for submitted producer");
        } catch (...) {
            m.fault = true;
            throw;
        }
        s.state = Impl::State::acquired;
        out.owner_ = this;
        out.slot_ = i;
        out.value_ = s.produced;
        out.texture_ = s.thumbnail.Get();
        return true;
    }
    return false;
}
void Meter::finish(Lease& lease) {
    auto& m = *impl_;
    std::lock_guard g(m.lock);
    if (lease.owner_ != this || lease.slot_ >= m.slots.size())
        throw std::invalid_argument("Foreign or finished screen lease");
    auto& s = m.slots[lease.slot_];
    if (s.state != Impl::State::acquired || s.produced != lease.value_)
        throw std::logic_error("Stale screen lease");
    // A failed signal must never return the slot to the producer. Clear the borrowed handle
    // even on failure so that the caller cannot accidentally consume it a second time.
    lease.owner_ = nullptr;
    lease.texture_ = nullptr;
    s.state = Impl::State::retired;
    m.consumerNeedsFence = true;
    try {
        signal(m.consumer.Get(), m.done.Get(), m.read);
    } catch (...) {
        m.fault = true;
        throw;
    }
    m.consumerNeedsFence = false;
    s.consumed = m.read;
}
bool Meter::discard(Stamp exact) {
    auto& m = *impl_;
    std::lock_guard g(m.lock);
    for (auto& s : m.slots)
        if (s.state == Impl::State::published && s.stamp == exact) {
            s.state = Impl::State::retired;
            return true;
        }
    return false;
}
bool Meter::try_retire() noexcept {
    auto& m = *impl_;
    m.closing = true;
    try {
        std::unique_lock guard(m.lock, std::try_to_lock);
        if (!guard)
            return false;
        if (m.has_lease())
            return false;
        if (FAILED(m.device->GetDeviceRemovedReason()))
            return true;
        m.seal_queues();
        return completed(m.ready.Get()) >= m.written && completed(m.done.Get()) >= m.read;
    } catch (...) {
        return false;
    }
}
} // namespace flvr::screen
