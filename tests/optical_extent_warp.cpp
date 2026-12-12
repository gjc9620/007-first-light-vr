// SPDX-License-Identifier: GPL-3.0-or-later
// One synthetic stereo frame per extent. No window, swapchain, or VR runtime.
#include "../integrations/scene-camera/linear_eye.hpp"
#include "../integrations/scene-camera/stereo_exposure.hpp"
#include "../integrations/scene-camera/source_witness.hpp"
#ifndef FLVR_PRECOMPILED_EYE_SHADERS
#error This fixture must test the same embedded bytecode as FirstLightSceneStereo.
#endif
#include <dxgi1_4.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using Microsoft::WRL::ComPtr;
using Pixel = std::array<uint16_t, 4>; // RGBA16F bits
constexpr UINT originalWidth = 1500, trimmedWidth = 1116, visibleWidth = 1100, height = 1100;
constexpr UINT trim = (originalWidth - trimmedWidth) / 2, visibleOrigin = (originalWidth - visibleWidth) / 2;
constexpr size_t visiblePixels = size_t(visibleWidth) * height;
constexpr auto shaderRead = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
static_assert(sizeof(Pixel) == 8 && trim == 192 && visibleOrigin == 200 && (trimmedWidth - visibleWidth) / 2 == 8);

void check(HRESULT hr, const char* what) {
    if (FAILED(hr))
        throw std::runtime_error(std::format("{}: 0x{:08X}", what, unsigned(hr)));
}
bool unavailable(HRESULT hr) {
    return hr == DXGI_ERROR_NOT_FOUND || hr == DXGI_ERROR_UNSUPPORTED || hr == E_NOTIMPL;
}
// All source components are exactly representable in R11G11B10. One channel is
// always 1.5. The two views have different dominant channels and spatial patterns.
Pixel source_pixel(UINT x, UINT y, unsigned eye) {
    const UINT mix = x * 131u + y * 237u + ((x * y) ^ (x >> 2)) + 53u * eye;
    const unsigned dominant = ((x / 17u + y / 23u) + eye) % 3u;
    Pixel p{};
    p[dominant] = 0x3e00; // 1.5
    p[(dominant + 1) % 3] = uint16_t(0x2c00u + ((mix ^ (y >> 1)) & 127u) * 32u);
    p[(dominant + 2) % 3] = uint16_t(0x3000u + (((mix >> 3) ^ x) & 63u) * 32u);
    p[3] = 0x3c00;
    return p;
}
uint32_t pack(const Pixel& p) {
    return (uint32_t(p[0]) >> 4) | ((uint32_t(p[1]) >> 4) << 11) | ((uint32_t(p[2]) >> 5) << 22);
}
Pixel graded_pixel(UINT x, UINT y, unsigned eye) {
    auto p = source_pixel(x, y, eye);
    // GPU curve is 2 * rgb / (1 + 2 * 1.5) = 0.5 * rgb. Each positive,
    // normal half has an exact result one exponent lower, including at the extrema.
    for (unsigned c = 0; c < 3; ++c)
        p[c] -= 0x0400;
    return p;
}

D3D12_RESOURCE_DESC image(UINT width, UINT rows, DXGI_FORMAT format) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = width;
    d.Height = rows;
    d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Format = format;
    return d;
}
ComPtr<ID3D12Resource> allocate(ID3D12Device* device, D3D12_HEAP_TYPE type, const D3D12_RESOURCE_DESC& desc,
                                D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = type;
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    ComPtr<ID3D12Resource> result;
    check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
                                          IID_PPV_ARGS(&result)), "allocate fixture resource");
    return result;
}
ComPtr<ID3D12Resource> staging(ID3D12Device* device, UINT64 bytes, D3D12_HEAP_TYPE type) {
    auto desc = image(1, 1, DXGI_FORMAT_UNKNOWN);
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Width = bytes;
    return allocate(device, type, desc, type == D3D12_HEAP_TYPE_READBACK ? D3D12_RESOURCE_STATE_COPY_DEST
                                                                         : D3D12_RESOURCE_STATE_GENERIC_READ);
}
void transition(ID3D12GraphicsCommandList* cmd, ID3D12Resource* texture, D3D12_RESOURCE_STATES from,
                D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {texture, 0, from, to};
    cmd->ResourceBarrier(1, &b);
}
struct Upload {
    ComPtr<ID3D12Resource> texture, upload;
};
template <class Texel>
Upload upload_image(ID3D12Device* device, ID3D12GraphicsCommandList* cmd, UINT width, UINT rows, DXGI_FORMAT format,
                    const auto& texel) {
    auto desc = image(width, rows, format);
    D3D12_TEXTURE_COPY_LOCATION from{}, to{};
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    UINT64 bytes{}, rowBytes{};
    device->GetCopyableFootprints(&desc, 0, 1, 0, &from.PlacedFootprint, nullptr, &rowBytes, &bytes);
    if (rowBytes != uint64_t(width) * sizeof(Texel))
        throw std::runtime_error("unexpected source row size");
    Upload result{allocate(device, D3D12_HEAP_TYPE_DEFAULT, desc, D3D12_RESOURCE_STATE_COPY_DEST),
                  staging(device, bytes, D3D12_HEAP_TYPE_UPLOAD)};
    D3D12_RANGE noRead{};
    void* memory{};
    check(result.upload->Map(0, &noRead, &memory), "map synthetic input");
    const auto& fp = from.PlacedFootprint;
    for (UINT y = 0; y < rows; ++y) {
        auto* row = reinterpret_cast<Texel*>(static_cast<BYTE*>(memory) + fp.Offset + size_t(y) * fp.Footprint.RowPitch);
        for (UINT x = 0; x < width; ++x)
            row[x] = texel(x, y);
    }
    result.upload->Unmap(0, nullptr);
    from.pResource = result.upload.Get();
    to.pResource = result.texture.Get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    cmd->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    transition(cmd, result.texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, shaderRead);
    return result;
}

struct VisibleReadback {
    ComPtr<ID3D12Resource> data;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 bytes{};
    void record(ID3D12Device* device, ID3D12GraphicsCommandList* cmd, ID3D12Resource* output, UINT width) {
        const auto d = output->GetDesc();
        if (d.Width != width || d.Height != height || d.Format != DXGI_FORMAT_R16G16B16A16_FLOAT)
            throw std::runtime_error("unexpected converted eye extent or format");
        const auto desc = image(visibleWidth, height, d.Format);
        device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, &bytes);
        data = staging(device, bytes, D3D12_HEAP_TYPE_READBACK);
        const UINT left = (width - visibleWidth) / 2;
        const D3D12_BOX visible{left, 0, 0, left + visibleWidth, height, 1};
        D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
        src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        src.pResource = output;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.pResource = data.Get();
        dst.PlacedFootprint = footprint;
        transition(cmd, output, shaderRead, D3D12_RESOURCE_STATE_COPY_SOURCE);
        cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, &visible);
        transition(cmd, output, D3D12_RESOURCE_STATE_COPY_SOURCE, shaderRead);
    }
    std::vector<Pixel> unpack() const {
        std::vector<Pixel> values(visiblePixels);
        D3D12_RANGE read{0, size_t(bytes)}, noWrite{};
        void* memory{};
        check(data->Map(0, &read, &memory), "map visible RGBA16F");
        for (UINT y = 0; y < height; ++y) {
            const auto* row = static_cast<const BYTE*>(memory) + footprint.Offset + size_t(y) * footprint.Footprint.RowPitch;
            std::memcpy(values.data() + size_t(y) * visibleWidth, row, visibleWidth * sizeof(Pixel));
        }
        data->Unmap(0, &noWrite);
        return values;
    }
};

void check_witness_rebinding(ID3D12Device* device, ID3D12CommandQueue* queue, ID3D12CommandAllocator* allocator,
                             ID3D12GraphicsCommandList* cmd, ID3D12Fence* fence, flvr::witness::Sampler& sampler) {
    std::array<flvr::witness::Slot, 2> slots{flvr::witness::Slot(device), flvr::witness::Slot(device)};
    std::array<Upload, 3> sources;
    struct Frame { unsigned slot, left, right; };
    constexpr Frame frames[]{{0,0,1}, {1,1,2}, {0,0,1}, {0,2,1}, {1,1,0}, {0,2,1}};
    bool first = true;
    UINT64 done = fence->GetCompletedValue();
    for (auto frame : frames) {
        check(allocator->Reset(), "reset witness allocator after fence");
        check(cmd->Reset(allocator, nullptr), "reset witness list");
        if (first) {
            for (unsigned i = 0; i < sources.size(); ++i)
                sources[i] = upload_image<uint32_t>(device, cmd, 32, 32, DXGI_FORMAT_R11G11B10_FLOAT,
                    [i](UINT x, UINT y) { return pack(source_pixel(x, y, i)); });
            first = false;
        }
        auto& slot = slots[frame.slot];
        sampler.record(cmd, slot, {sources[frame.left].texture.Get(), sources[frame.right].texture.Get()});
        check(cmd->Close(), "finish witness sample");
        ID3D12CommandList* lists[]{cmd};
        queue->ExecuteCommandLists(1, lists);
        check(queue->Signal(fence, ++done), "signal witness sample");
        check(fence->SetEventOnCompletion(done, nullptr), "finish witness sample before rebinding");
        check(device->GetDeviceRemovedReason(), "witness sample device health");
        const auto observed = slot.read_after_fence();
        for (UINT y = 0; y < 16; ++y)
            for (UINT x = 0; x < 16; ++x)
                for (unsigned eye = 0; eye < 2; ++eye)
                    if (observed[eye][16*y+x] != pack(source_pixel(2*x+1, 2*y+1, eye ? frame.right : frame.left)))
                        throw std::runtime_error("witness sampled a stale eye descriptor");
    }
}

int run() {
    ComPtr<IDXGIFactory4> factory;
    check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "DXGI factory");
    ComPtr<IDXGIAdapter1> warp;
    auto hr = factory->EnumWarpAdapter(IID_PPV_ARGS(&warp));
    if (unavailable(hr))
        return 77;
    check(hr, "EnumWarpAdapter");
    DXGI_ADAPTER_DESC1 adapter{};
    check(warp->GetDesc1(&adapter), "WARP adapter description");
    if (!(adapter.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
        throw std::runtime_error("WARP software flag missing");
    ComPtr<ID3D12Device> device;
    hr = D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
    if (unavailable(hr))
        return 77;
    check(hr, "create WARP device");
    const auto luid = device->GetAdapterLuid();
    if (luid.HighPart != adapter.AdapterLuid.HighPart || luid.LowPart != adapter.AdapterLuid.LowPart)
        throw std::runtime_error("WARP adapter LUID mismatch");
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12Fence> fence;
    check(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)), "software queue");
    check(device->CreateCommandAllocator(qd.Type, IID_PPV_ARGS(&allocator)), "allocator");
    check(device->CreateCommandList(0, qd.Type, allocator.Get(), nullptr, IID_PPV_ARGS(&cmd)), "direct list");
    check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "fixture fence");
    flvr::witness::Sampler sampler(device.Get());
    flvr::witness::Slot grid(device.Get());
    flvr::PackedEyeConverter converter(device.Get());
    flvr::LinearEyeSlot slot(device.Get());
    const auto gain = upload_image<uint16_t>(device.Get(), cmd.Get(), 1, 1, DXGI_FORMAT_R16_FLOAT,
                                             [](UINT, UINT) { return uint16_t{0x4000}; }); // 2.0
    std::array<std::vector<Pixel>, 2> original, automatic;
    for (const UINT width : {originalWidth, trimmedWidth}) {
        const bool baseline = width == originalWidth;
        if (!baseline) {
            check(allocator->Reset(), "reuse allocator after fence");
            check(cmd->Reset(allocator.Get(), nullptr), "reuse list after fence");
        }
        const UINT origin = baseline ? 0 : trim;
        std::array<Upload, 2> inputs;
        std::array<VisibleReadback, 2> outputs, metered;
        flvr::StereoExposure meter(device.Get());
        flvr::LinearEyeSlot autoSlot(device.Get());
        for (unsigned eye = 0; eye < 2; ++eye)
            inputs[eye] = upload_image<uint32_t>(device.Get(), cmd.Get(), width, height, DXGI_FORMAT_R11G11B10_FLOAT,
                [origin, eye](UINT x, UINT y) { return pack(source_pixel(origin + x, y, eye)); });
        const std::array<ID3D12Resource*,2> eyes{inputs[0].texture.Get(),inputs[1].texture.Get()};
        sampler.record(cmd.Get(),grid,eyes);
        bool refused=false;
        try{meter.record(cmd.Get(),0,eyes,0.f,0.f,{width/2,0});}
        catch(const std::invalid_argument&){refused=true;}
        if(!refused)throw std::runtime_error("invalid metering inset accepted");
        auto* exposure=meter.record(cmd.Get(),0,eyes,0.f,0.f,{baseline?trim:0u,0u});
        converter.record(cmd.Get(), autoSlot, eyes, exposure);
        for(unsigned eye=0;eye<2;++eye)
            metered[eye].record(device.Get(),cmd.Get(),autoSlot.output(eye),width);
        converter.record(cmd.Get(), slot, eyes, gain.texture.Get());
        for (unsigned eye = 0; eye < 2; ++eye)
            outputs[eye].record(device.Get(), cmd.Get(), slot.output(eye), width);
        check(cmd->Close(), "finish conversion and visible readbacks");
        ID3D12CommandList* batch[]{cmd.Get()};
        queue->ExecuteCommandLists(1, batch);
        const UINT64 done = baseline ? 1 : 2;
        check(queue->Signal(fence.Get(), done), "signal fixture fence");
        check(fence->SetEventOnCompletion(done, nullptr), "wait for fixture copy");
        check(device->GetDeviceRemovedReason(), "WARP device health");
        const auto observed=grid.read_after_fence();
        for(unsigned eye=0;eye<2;++eye)
            for(UINT y=0;y<16;++y)
                for(UINT x=0;x<16;++x){
                    const auto sx=origin+(x*2+1)*width/32;
                    const auto sy=(y*2+1)*height/32;
                    if(observed[eye][16*y+x]!=pack(source_pixel(sx,sy,eye)))
                        throw std::runtime_error("embedded source witness sampled the wrong pixel");
                }
        std::cout<<"Embedded witness checked 512 packed samples at width "<<width<<".\n";
        for (unsigned eye = 0; eye < 2; ++eye) {
            auto fromMeter=metered[eye].unpack();
            if(baseline)automatic[eye]=std::move(fromMeter);
            else if(fromMeter!=automatic[eye])throw std::runtime_error("automatic gain changed visible output");
            auto pixels = outputs[eye].unpack();
            if(automatic[eye]==pixels)throw std::runtime_error("automatic gain unexpectedly matches 2x control");
            size_t varied{};
            for (UINT y = 0; y < height; ++y)
                for (UINT x = 0; x < visibleWidth; ++x) {
                    const auto i = size_t(y) * visibleWidth + x;
                    const auto expected = graded_pixel(visibleOrigin + x, y, eye);
                    for (unsigned c = 0; c < 4; ++c) {
                        const auto actual = pixels[i][c];
                        if (actual != expected[c] || (!baseline && actual != original[eye][i][c]))
                            throw std::runtime_error(std::format("width={} eye={} x={} y={} channel={} expected={:04X} "
                                "observed={:04X} baseline={:04X}", width, eye, x, y, c, expected[c], actual,
                                baseline ? actual : original[eye][i][c]));
                    }
                    varied += pixels[i] != pixels[0];
                }
            if (varied < visiblePixels / 2)
                throw std::runtime_error("converted spatial pattern lost variation");
            if (baseline)
                original[eye] = std::move(pixels);
        }
    }
    check_witness_rebinding(device.Get(), queue.Get(), allocator.Get(), cmd.Get(), fence.Get(), sampler);
    std::cout << "Verified six witness frames across two slots, including left-only and right-only rebinding.\n";
    size_t distinct{};
    for (size_t i = 0; i < visiblePixels; ++i)
        distinct += original[0][i] != original[1][i];
    if (distinct != visiblePixels)
        throw std::runtime_error("converted left/right pixel identity mismatch");
    std::cout << "Matched production auto-exposure preserved both complete visible eye regions.\n";
    std::cout << std::format("WARP: native-width {} and trimmed-width {} preserved {} corresponding RGBA16F "
                            "components exactly. Both {}x{} crops matched the shared 2x gain curve; "
                            "all {} left/right pixel pairs differed.\n",
                            originalWidth, trimmedWidth, visiblePixels * 2 * 4, visibleWidth, height, distinct);
    return 0;
}
}

int main() {
    try {
        auto code = run();
        if (code == 77)
            std::cout << "SKIP: software D3D12 WARP unavailable.\n";
        return code;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
