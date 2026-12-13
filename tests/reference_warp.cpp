// SPDX-License-Identifier: GPL-3.0-or-later
// Opt-in integration test. Only WARP is selected. The composition swapchain has no HWND or visual.
#include "../integrations/scene-camera/screen_meter.hpp"
#include "../integrations/scene-camera/owned_layout.hpp"
#include "../integrations/scene-camera/live_meter/meter.hpp"
#include "../integrations/scene-camera/reference_meter.hpp"
#include "../integrations/scene-camera/linear_eye.hpp"
#include <DirectXPackedVector.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using Microsoft::WRL::ComPtr;
using namespace DirectX::PackedVector;
using flvr::screen::Stamp;
constexpr UINT w = 192, h = 128;
constexpr auto psRead = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
constexpr float gainValue = .75f;

void check(HRESULT hr, const char* what) {
    if (FAILED(hr))
        throw std::runtime_error(std::format("{}: 0x{:08X}", what, unsigned(hr)));
}
void require(bool valid, const char* what) {
    if (!valid)
        throw std::runtime_error(what);
}
struct Unsupported {
    const char* operation;
    HRESULT hr;
};
bool unavailable(HRESULT hr) { return hr == DXGI_ERROR_UNSUPPORTED || hr == DXGI_ERROR_NOT_FOUND || hr == E_NOTIMPL; }

struct Queue {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    UINT64 serial{};
    struct Batch {
        ComPtr<ID3D12CommandAllocator> alloc;
        ComPtr<ID3D12GraphicsCommandList> list;
    };
    std::vector<Batch> pending;
    explicit Queue(ID3D12Device* d) : device(d) {
        D3D12_COMMAND_QUEUE_DESC desc{};
        desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(d->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)), "DIRECT queue");
        check(d->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "test fence");
    }
    template <class F> void record(F&& fn) {
        Batch b;
        check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&b.alloc)), "allocator");
        check(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, b.alloc.Get(), nullptr,
                                        IID_PPV_ARGS(&b.list)),
              "list");
        fn(b.list.Get());
        check(b.list->Close(), "close list");
        pending.push_back(std::move(b));
        ID3D12CommandList* lists[]{pending.back().list.Get()};
        queue->ExecuteCommandLists(1, lists);
    }
    void complete() {
        check(queue->Signal(fence.Get(), ++serial), "test completion signal");
        check(fence->SetEventOnCompletion(serial, nullptr), "wait for test completion");
        check(device->GetDeviceRemovedReason(), "WARP device health");
        pending.clear();
    }
};
D3D12_RESOURCE_DESC image_desc(UINT x, UINT y, DXGI_FORMAT f) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = x;
    d.Height = y;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Format = f;
    return d;
}
D3D12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE type) {
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = type;
    hp.CreationNodeMask = hp.VisibleNodeMask = 1;
    return hp;
}
ComPtr<ID3D12Resource> buffer(ID3D12Device* d, UINT64 bytes, D3D12_HEAP_TYPE type) {
    auto rd = image_desc(1, 1, DXGI_FORMAT_UNKNOWN);
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    rd.Width = bytes;
    auto hp = heap(type);
    ComPtr<ID3D12Resource> r;
    check(d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                     type == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ
                                                                    : D3D12_RESOURCE_STATE_COPY_DEST,
                                     nullptr, IID_PPV_ARGS(&r)),
          "test buffer");
    return r;
}
ComPtr<ID3D12Resource> texture(ID3D12Device* device, const D3D12_RESOURCE_DESC& d,
                               ID3D12Device10* enhanced = nullptr) {
    auto hp = heap(D3D12_HEAP_TYPE_DEFAULT);
    ComPtr<ID3D12Resource> out;
    if (enhanced) {
        D3D12_RESOURCE_DESC1 rd{};
        rd.Dimension = d.Dimension;
        rd.Width = d.Width;
        rd.Height = d.Height;
        rd.DepthOrArraySize = 1;
        rd.MipLevels = 1;
        rd.SampleDesc = d.SampleDesc;
        rd.Format = d.Format;
        check(enhanced->CreateCommittedResource3(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_BARRIER_LAYOUT_COPY_DEST,
                                                 nullptr, nullptr, 0, nullptr, IID_PPV_ARGS(&out)),
              "enhanced eye texture");
    } else {
        check(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                              IID_PPV_ARGS(&out)),
              "legacy texture");
    }
    return out;
}
struct Upload {
    ComPtr<ID3D12Resource> data;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
};
Upload upload(ID3D12Device* dev, const D3D12_RESOURCE_DESC& d, const void* src, UINT rowBytes) {
    Upload u;
    UINT rows{};
    UINT64 actualRow{}, bytes{};
    dev->GetCopyableFootprints(&d, 0, 1, 0, &u.fp, &rows, &actualRow, &bytes);
    require(rows == d.Height && actualRow == rowBytes, "input row layout mismatch");
    u.data = buffer(dev, bytes, D3D12_HEAP_TYPE_UPLOAD);
    BYTE* mapped{};
    D3D12_RANGE none{};
    check(u.data->Map(0, &none, reinterpret_cast<void**>(&mapped)), "map upload");
    auto* p = static_cast<const BYTE*>(src);
    for (UINT y = 0; y < rows; ++y)
        std::memcpy(mapped + u.fp.Offset + size_t(y) * u.fp.Footprint.RowPitch, p + size_t(y) * rowBytes, rowBytes);
    u.data->Unmap(0, nullptr);
    return u;
}
void fill(ID3D12GraphicsCommandList* list, ID3D12Resource* target, const Upload& u) {
    D3D12_TEXTURE_COPY_LOCATION from{}, to{};
    from.pResource = u.data.Get();
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.PlacedFootprint = u.fp;
    to.pResource = target;
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
}
void transition(ID3D12GraphicsCommandList* list, ID3D12Resource* r, D3D12_RESOURCE_STATES before,
                D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {r, 0, before, after};
    list->ResourceBarrier(1, &b);
}
void readable(ID3D12GraphicsCommandList* cmd, ID3D12Resource* r, bool enhanced) {
    if (!enhanced) {
        transition(cmd, r, D3D12_RESOURCE_STATE_COPY_DEST, psRead);
        return;
    }
    ComPtr<ID3D12GraphicsCommandList7> list;
    check(cmd->QueryInterface(IID_PPV_ARGS(&list)), "list7");
    D3D12_TEXTURE_BARRIER b{};
    b.SyncBefore = D3D12_BARRIER_SYNC_COPY;
    b.SyncAfter = D3D12_BARRIER_SYNC_PIXEL_SHADING | D3D12_BARRIER_SYNC_COMPUTE_SHADING;
    b.AccessBefore = D3D12_BARRIER_ACCESS_COPY_DEST;
    b.AccessAfter = D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
    b.LayoutBefore = D3D12_BARRIER_LAYOUT_COPY_DEST;
    b.LayoutAfter = D3D12_BARRIER_LAYOUT_SHADER_RESOURCE;
    b.pResource = r;
    b.Subresources = {0, 1, 0, 1, 0, 1};
    D3D12_BARRIER_GROUP g{};
    g.Type = D3D12_BARRIER_TYPE_TEXTURE;
    g.NumBarriers = 1;
    g.pTextureBarriers = &b;
    list->Barrier(1, &g);
}
struct Pattern {
    std::vector<UINT> eyes;
    std::array<std::vector<UINT>, 3> main;
};
constexpr std::array<float, 3> exposures{1.25f, 0.f, -1.25f}; // Middle image simulates a black transition.
BYTE srgb(float value) {
    auto encoded = value <= .0031308f ? 12.92f * value : 1.055f * std::pow(value, 1.f / 2.4f) - .055f;
    return static_cast<BYTE>(std::lround(std::clamp(encoded, 0.f, 1.f) * 255.f));
}
Pattern pattern() {
    Pattern result;
    result.eyes.resize(w * h);
    for (auto& image : result.main)
        image.resize(w * h);
    for (UINT y = 0; y < h; ++y)
        for (UINT x = 0; x < w; ++x) {
            const double u = (x / 2 + .5) / 96., v = (y / 2 + .5) / 64.;
            const auto a = std::sin(6.283185307 * (13.7 * u + 3.2 * v)),
                       b = std::sin(6.283185307 * (2.3 * u - 10.2 * v)),
                       c = std::cos(6.283185307 * (7.1 * u + 8 * v));
            const float l = .19f + float(.080 * a + .065 * b + .025 * c);
            XMFLOAT3PK packed(l * (1.f + .12f * float(c)) / gainValue, l / gainValue,
                              l * (1.f + .16f * float(b)) / gainValue);
            const auto word = packed.v;
            result.eyes[y * w + x] = word;
            const std::array<float, 3> rgb{XMConvertHalfToFloat(UINT16((word & 2047) << 4)),
                                           XMConvertHalfToFloat(UINT16(((word >> 11) & 2047) << 4)),
                                           XMConvertHalfToFloat(UINT16((word >> 22) << 5))};
            for (unsigned n = 0; n < 3; ++n) {
                const auto g = gainValue * std::exp2(exposures[n]);
                const auto denom = 1.f + g * (*std::max_element(rgb.begin(), rgb.end()));
                UINT output = 0xff000000u;
                if (n != 1)
                    for (unsigned ch = 0; ch < 3; ++ch)
                        output |= UINT(srgb(g * rgb[ch] / denom)) << (8 * ch);
                result.main[n][y * w + x] = output;
            }
        }
    return result;
}
using EyePixels = std::array<std::array<UINT16, 4>, 2>;
constexpr UINT markerX = 5, markerY = 5;
constexpr UINT64 pixelStride = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;

void copy_eye_markers(ID3D12GraphicsCommandList* list, const flvr::LinearEyeSlot& slot, ID3D12Resource* destination) {
    D3D12_BOX marker{markerX, markerY, 0, markerX + 1, markerY + 1, 1};
    for (unsigned i = 0; i < 2; ++i) {
        D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
        src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        src.pResource = slot.output(i);
        dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.pResource = destination;
        dst.PlacedFootprint = {i * pixelStride,
                               {DXGI_FORMAT_R16G16B16A16_FLOAT, 1, 1, 1, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT}};
        transition(list, src.pResource, psRead, D3D12_RESOURCE_STATE_COPY_SOURCE);
        list->CopyTextureRegion(&dst, 0, 0, 0, &src, &marker);
        transition(list, src.pResource, D3D12_RESOURCE_STATE_COPY_SOURCE, psRead);
    }
}

EyePixels verify_eye_markers(ID3D12Resource* readback, const std::array<UINT, 2>& words, float scale) {
    EyePixels pixels{};
    BYTE* bytes{};
    D3D12_RANGE range{0, pixelStride + sizeof(pixels[0])}, none{};
    check(readback->Map(0, &range, reinterpret_cast<void**>(&bytes)), "map graded eye markers");
    for (unsigned i = 0; i < 2; ++i)
        std::memcpy(pixels[i].data(), bytes + i * pixelStride, sizeof(pixels[i]));
    readback->Unmap(0, &none);
    for (unsigned i = 0; i < 2; ++i) {
        const UINT p = words[i];
        const std::array<float, 3> rgb{XMConvertHalfToFloat(UINT16((p & 2047) << 4)),
                                       XMConvertHalfToFloat(UINT16(((p >> 11) & 2047) << 4)),
                                       XMConvertHalfToFloat(UINT16((p >> 22) << 5))};
        const float gain = gainValue * scale;
        const float divisor = 1.f + gain * *std::max_element(rgb.begin(), rgb.end());
        for (unsigned c = 0; c < 3; ++c)
            require(std::abs(XMConvertHalfToFloat(pixels[i][c]) - gain * rgb[c] / divisor) <= .0005f,
                    "converted RGB does not match the eye's input and common compensation");
        require(pixels[i][3] == XMConvertFloatToHalf(1.f), "invalid output alpha");
    }
    require(pixels[0] != pixels[1], "distinct eye markers became identical");
    return pixels;
}

void reference_conversion(ID3D12Device10* device, Queue& source, Queue& consumer, IDXGISwapChain3* swap,
                          const Pattern& colors, const Upload& primary, ID3D12Resource* left, ID3D12Resource* gain) {
    using namespace std::chrono_literals;
    auto rightPixels = colors.eyes;
    const auto marker = markerY * w + markerX;
    rightPixels[marker] = XMFLOAT3PK(.65f, .125f, .3125f).v;
    const std::array<UINT, 2> words{colors.eyes[marker], rightPixels[marker]};
    const auto desc = image_desc(w, h, DXGI_FORMAT_R11G11B10_FLOAT);
    auto right = texture(device, desc, device);
    auto rightData = upload(device, desc, rightPixels.data(), w * 4);
    const std::array<ID3D12Resource*, 2> eyes{left, right.Get()};
    auto readback = buffer(device, 2 * pixelStride, D3D12_HEAP_TYPE_READBACK);
    flvr::PackedEyeConverter convert(device);
    flvr::LinearEyeSlot slot(device);
    flvr::preview::ReferenceMeter reference;
    ComPtr<ID3D12Resource> back;
    check(swap->GetBuffer(swap->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&back)), "E2E current buffer");
    std::array<float, 16> projection{};
    projection[0] = float(h) / w;
    projection[5] = 1.f;
    projection[11] = -1.f;
    projection[14] = .05f;
    uint64_t serial = 0, camera = 1;
    auto* currentSource=source.queue.Get();
    auto begin = [&](bool request) {
        ++serial;
        const Stamp stamp{1, serial, serial};
        // Build a new primary projection for every offer, including after asynchronous setup.
        const auto view =
            flvr::preview::PrimaryProjection::decode(projection, 1, serial, serial, camera, GetTickCount64());
        const flvr::preview::ReferenceFrame frame{true, request, camera, view, swap, currentSource, w, h};
        return reference.begin(consumer.queue.Get(), frame, stamp, 1, 90.f, true,
                               consumer.fence->GetCompletedValue());
    };
    auto draw = [&](bool measure,bool night=false) {
        const auto index = unsigned(serial % 3);
        flvr::preview::ReferenceFrame settings{};
        settings.nightStereo=night;
        const float scale = settings.stereoScale(reference.multiplier());
        consumer.record([&](auto* cmd) {
            ComPtr<ID3D12GraphicsCommandList7> list;
            check(cmd->QueryInterface(IID_PPV_ARGS(&list)), "enhanced measurement list");
            const std::array<int,2> layouts{D3D12_BARRIER_LAYOUT_SHADER_RESOURCE,D3D12_BARRIER_LAYOUT_SHADER_RESOURCE};
            flvr::gpu::sample_owned_layouts(list.Get(), eyes, layouts, true, measure);
            if (measure)
                reference.record(cmd, index, eyes, gain);
            convert.record(cmd, slot, eyes, gain, scale);
            flvr::gpu::sample_owned_layouts(list.Get(), eyes, layouts, false, measure);
            copy_eye_markers(cmd, slot, readback.Get());
        });
        consumer.complete();
        reference.finish(index, consumer.serial);
        return verify_eye_markers(readback.Get(), words, scale);
    };
    try {
        source.record([&](auto* cmd) {
            transition(cmd, back.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
            fill(cmd, back.Get(), primary);
            transition(cmd, back.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
        });
        source.complete();
        back.Reset();
        consumer.record([&](auto* cmd) {
            fill(cmd, right.Get(), rightData);
            readable(cmd, right.Get(), true);
        });
        consumer.complete();
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        while (!begin(true)) {
            require(std::chrono::steady_clock::now() < deadline, "production reference meter failed to initialize");
            std::this_thread::sleep_for(8ms);
        }
        draw(true); // Warm the asynchronous meter and the converter before testing the 400 ms freshness window.
        ++camera;
        require(begin(true), "first reference unavailable");
        require(reference.multiplier() == 1.f, "first frame after warmup inherited correction");
        const auto baseline = draw(true);
        std::this_thread::sleep_for(25ms);
        require(begin(true), "second reference unavailable");
        require(reference.multiplier() == 1.f, "a single reading changed exposure");
        require(draw(true) == baseline, "a single reading changed eye colors");
        std::this_thread::sleep_for(25ms);
        require(!begin(false), "unsampled frame started a measurement");
        const float corrected = reference.multiplier();
        require(corrected > 1.01f, "two stable brighter references failed to raise the shared correction");
        const auto adjusted = draw(false);
        for (unsigned eye = 0; eye < 2; ++eye)
            for (unsigned c = 0; c < 3; ++c)
                require(adjusted[eye][c] > baseline[eye][c], "a graded eye channel did not brighten");
        ++camera;
        require(!begin(false), "cut with no requested reading started a measurement");
        require(reference.multiplier() == 1.f, "camera cut kept the previous correction");
        require(draw(false) == baseline, "camera cut did not restore both exact baseline pixels");
        require(!begin(false), "manual dimming requested a primary image");
        const auto night=draw(false,true);
        for(unsigned eye=0;eye<2;++eye)
            for(unsigned c=0;c<3;++c)
                require(night[eye][c]<baseline[eye][c],"night mode did not reduce both independent markers");
        require(!begin(false)&&draw(false)==baseline, "night mode left a residual color shift");
        std::cout<<"Manual -2.25 EV on both eye markers, exact neutral restoration.\n";
        std::cout << std::format(
            "ReferenceMeter + PackedEyeConverter: 1 -> {:.5f} -> 1; both independent RGBA16F eye markers verified.\n",
            corrected);
        // The presentation queue may be replaced while the eye session stays alive.
        Queue replacement(device);
        ComPtr<IDXGIFactory4> factory;
        check(swap->GetParent(IID_PPV_ARGS(&factory)), "composition parent");
        DXGI_SWAP_CHAIN_DESC1 settings{};
        check(swap->GetDesc1(&settings),"composition description");
        ComPtr<IDXGISwapChain1> another;
        check(factory->CreateSwapChainForComposition(replacement.queue.Get(), &settings, nullptr, &another),
              "replacement swap");
        ComPtr<IDXGISwapChain3> current;
        check(another.As(&current), "replacement swap interface");
        swap=current.Get();
        currentSource=replacement.queue.Get();
        check(swap->GetBuffer(swap->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&back)), "replacement buffer");
        replacement.record([&](auto* cmd) {
            transition(cmd, back.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
            fill(cmd, back.Get(), primary);
            transition(cmd, back.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
        });
        replacement.complete();
        back.Reset();
        const auto until=std::chrono::steady_clock::now()+10s;
        while(!begin(true)) {
            require(std::chrono::steady_clock::now()<until,"meter did not rebind to a replacement queue");
            std::this_thread::sleep_for(8ms);
        }
        require(draw(true)==baseline,"replacement producer inherited a correction");
        std::cout<<"Producer queue replacement accepted with neutral gain.\n";
        consumer.complete();
        source.complete();
    } catch (...) {
        reference.describe(std::cerr);
        std::cerr << '\n';
        source.complete();
        consumer.complete();
        throw;
    }
}

void run() {
    ComPtr<IDXGIFactory4> factory;
    check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "DXGI factory");
    ComPtr<IDXGIAdapter1> warp;
    auto hr = factory->EnumWarpAdapter(IID_PPV_ARGS(&warp));
    if (unavailable(hr))
        throw Unsupported{"WARP adapter", hr};
    check(hr, "EnumWarpAdapter");
    DXGI_ADAPTER_DESC1 ad{};
    check(warp->GetDesc1(&ad), "WARP description");
    require((ad.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0, "WARP was not a software adapter");
    ComPtr<ID3D12Device> device;
    hr = D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
    if (unavailable(hr))
        throw Unsupported{"WARP D3D12 device", hr};
    check(hr, "WARP D3D12 device");
    auto luid = device->GetAdapterLuid();
    require(luid.HighPart == ad.AdapterLuid.HighPart && luid.LowPart == ad.AdapterLuid.LowPart,
            "device adapter is not selected WARP");
    std::cout << std::format("EnumWarpAdapter verified software flag (0x{:X}), device LUID {:08X}:{:08X}.\n",
                             unsigned(ad.Flags), unsigned(luid.HighPart), luid.LowPart);
    Queue source(device.Get()), consumer(device.Get());
    require(source.queue.Get() != consumer.queue.Get(), "queues unexpectedly aliased");
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = w;
    desc.Height = h;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_SHADER_INPUT | DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    ComPtr<IDXGISwapChain1> sc;
    hr = factory->CreateSwapChainForComposition(source.queue.Get(), &desc, nullptr, &sc);
    if (unavailable(hr))
        throw Unsupported{"WARP composition swapchain", hr};
    check(hr, "unattached composition swapchain");
    ComPtr<IDXGISwapChain3> swap;
    check(sc.As(&swap), "swapchain3");
    D3D12_FEATURE_DATA_D3D12_OPTIONS12 opt{};
    ComPtr<ID3D12Device10> dev10;
    ComPtr<ID3D12GraphicsCommandList7> list7;
    auto optionHr = device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12, &opt, sizeof(opt));
    auto deviceHr = device.As(&dev10);
    HRESULT listHr = E_NOINTERFACE;
    consumer.record([&](auto* list) { listHr = list->QueryInterface(IID_PPV_ARGS(&list7)); });
    consumer.complete();
    list7.Reset();
    const bool enhanced =
        SUCCEEDED(optionHr) && opt.EnhancedBarriersSupported && SUCCEEDED(deviceHr) && SUCCEEDED(listHr);
    if (enhanced)
        std::cout << "WARP uses enhanced SHADER_RESOURCE for both R11 eye textures.\n";
    else
        std::cout << std::format(
            "WARP uses legacy eye barriers (OPTIONS12=0x{:08X} supported={}, Device10=0x{:08X}, List7=0x{:08X}).\n",
            unsigned(optionHr), bool(opt.EnhancedBarriersSupported), unsigned(deviceHr), unsigned(listHr));
    auto colors = pattern();
    auto eyeDesc = image_desc(w, h, DXGI_FORMAT_R11G11B10_FLOAT), gainDesc = image_desc(1, 1, DXGI_FORMAT_R16_FLOAT);
    std::array<ComPtr<ID3D12Resource>, 2> eyes;
    for (auto& e : eyes)
        e = texture(device.Get(), eyeDesc, enhanced ? dev10.Get() : nullptr);
    auto gain = texture(device.Get(), gainDesc);
    const auto hg = XMConvertFloatToHalf(gainValue);
    const auto eyeData = upload(device.Get(), eyeDesc, colors.eyes.data(), w * 4),
               gainData = upload(device.Get(), gainDesc, &hg, 2);
    std::array<Upload, 3> screens;
    for (unsigned i = 0; i < 3; ++i)
        screens[i] = upload(device.Get(), image_desc(w, h, desc.Format), colors.main[i].data(), w * 4);
    consumer.record([&](auto* list) {
        for (auto& e : eyes) {
            fill(list, e.Get(), eyeData);
            readable(list, e.Get(), enhanced);
        }
        fill(list, gain.Get(), gainData);
        readable(list, gain.Get(), false);
    });
    consumer.complete();
    flvr::screen::Meter screen(source.queue.Get(), consumer.queue.Get());
    flvr::meter::FixedMeter meter(device.Get(), 3);
    constexpr UINT64 stride = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
    auto output = buffer(device.Get(), 3 * stride, D3D12_HEAP_TYPE_READBACK);
    std::array<std::array<float, 4>, 3> previous{};
    std::array<ID3D12Resource*, 3> thumbnails{};
    // Each batch occupies all three slots before any consume. The shifted second batch reuses
    // each slot for different content and catches stale descriptors or retired images.
    try {
        for (unsigned batch = 0; batch < 2; ++batch) {
            std::array<Stamp, 3> ids{};
            for (unsigned i = 0; i < 3; ++i) {
                const auto seq = 1u + 3 * batch + i;
                ids[i] = {1, seq, seq};
                auto k = (i + batch) % 3;
                ComPtr<ID3D12Resource> back;
                check(swap->GetBuffer(swap->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&back)), "current buffer");
                source.record([&](auto* l) {
                    transition(l, back.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
                    fill(l, back.Get(), screens[k]);
                    transition(l, back.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT);
                });
                require(screen.publish(swap.Get(), source.queue.Get(), ids[i], true), "screen publication");
            }
            require(!screen.publish(swap.Get(), source.queue.Get(), {1, 100, 100}, true),
                    "filled slots were overwritten");
            for (unsigned i = 0; i < 3; ++i) {
                flvr::screen::Lease lease;
                require(screen.acquire(ids[i], lease, flvr::screen::Acquire::enqueue_gpu_wait),
                        "consumer did not acquire its original frame");
                thumbnails[i] = lease.texture();
                for (unsigned j = 0; j < i; ++j)
                    require(thumbnails[i] != thumbnails[j], "screen slots alias");
                consumer.record([&](auto* l) {
                    meter.record(l, i, lease.texture(), {eyes[0].Get(), eyes[1].Get()}, gain.Get(), 90.f, 90.f,
                                 float(w) / h, D3D12_RESOURCE_STATE_GENERIC_READ, enhanced);
                    auto* result = meter.output(i);
                    auto d = result->GetDesc();
                    require(d.Width == 1 && d.Height == 1 && d.Format == DXGI_FORMAT_R32G32B32A32_FLOAT,
                            "unexpected result shape");
                    D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
                    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                    src.pResource = result;
                    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                    dst.pResource = output.Get();
                    device->GetCopyableFootprints(&d, 0, 1, i * stride, &dst.PlacedFootprint, nullptr, nullptr,
                                                  nullptr);
                    transition(l, result, psRead, D3D12_RESOURCE_STATE_COPY_SOURCE);
                    l->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
                    transition(l, result, D3D12_RESOURCE_STATE_COPY_SOURCE, psRead);
                });
                screen.finish(lease);
            }
            consumer.complete();
            source.complete();
            std::array<std::array<float, 4>, 3> values{};
            BYTE* p{};
            D3D12_RANGE used{0, 2 * stride + sizeof(values[0])}, none{};
            check(output->Map(0, &used, reinterpret_cast<void**>(&p)), "map output");
            for (unsigned i = 0; i < 3; ++i)
                std::memcpy(values[i].data(), p + i * stride, sizeof(values[i]));
            output->Unmap(0, &none);
            for (unsigned i = 0; i < 3; ++i) {
                const auto k = (i + batch) % 3;
                const auto& v = values[i];
                std::cout << std::format("epoch={} slot={} expected_EV={} target={} accepted={} raw={} reason={}\n",
                                         ids[i].epoch, i, exposures[k], v[0], v[1], v[2], v[3]);
                require(std::all_of(v.begin(), v.end(), [](float f) { return std::isfinite(f); }),
                        "non-finite meter output");
                if (k == 1)
                    require(v[0] == 0.f && v[1] == 0.f && v[3] == 1.f,
                            "black image failed to reject with zero correction");
                else
                    require(v[1] == 1.f && v[3] == 0.f && std::abs(v[0] - exposures[k]) < .12f &&
                                std::abs(v[2] - exposures[k]) < .12f,
                            "unexpected accepted correction");
                if (batch)
                    require(previous[k] == v, "reused slot changed result for the same input");
                else
                    previous[k] = v;
            }
        }
        require(screen.try_retire(), "screen retirement incomplete after both explicit fences");
        if (enhanced)
            reference_conversion(dev10.Get(), source, consumer, swap.Get(), colors, screens[0], eyes[0].Get(), gain.Get());
        else
            std::cout << "ReferenceMeter + PackedEyeConverter subcase requires shared enhanced eye layout; skipped.\n";
    } catch (...) {
        source.complete();
        consumer.complete();
        throw;
    }
}
} // namespace
int main() {
    try {
        run();
        return 0;
    } catch (const Unsupported& e) {
        std::cout << std::format("SKIP: {} unavailable (0x{:08X}). No hardware fallback.\n", e.operation,
                                 unsigned(e.hr));
        return 77;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
