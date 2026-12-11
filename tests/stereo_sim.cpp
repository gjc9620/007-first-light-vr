// Off-screen D3D12 integration test. Parallel cameras render one frozen scene.
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include "stereo.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <system_error>

using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT width = 512, height = 256;
constexpr auto colorFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr auto depthFormat = DXGI_FORMAT_D32_FLOAT;

void check(HRESULT result, const char* operation) {
    if (FAILED(result)) throw std::system_error(static_cast<int>(result), std::system_category(), operation);
}

// Near red occluder, yellow marker a little in front of the green wall.
// Draw nearest first to require the depth buffer to preserve occlusion.
constexpr char shader[] = R"(
cbuffer Camera : register(b0) { float eyeX; float sceneX; };
struct V { float4 pos : SV_Position; float4 color : COLOR0; };
V vs(uint id : SV_VertexID) {
    const float2 corners[] = { float2(0,0), float2(1,0), float2(1,1),
                               float2(0,0), float2(1,1), float2(0,1) };
    const float4 rects[] = { float4(-.18,-.12,.18,.12), float4(.72,-.08,.775,.08),
                             float4(-1.3,-.7,1.3,.7) };
    const float depths[] = { 1, 3.95, 4 };
    const float4 colors[] = { float4(1,0,0,1), float4(1,1,0,1), float4(0,1,0,1) };
    uint quad = id / 6;
    float4 r = rects[quad];
    float2 xy = lerp(r.xy, r.zw, corners[id % 6]);
    float z = depths[quad];
    V result;
    result.pos = float4(xy.x + sceneX - eyeX, xy.y, z - .1, z);
    result.color = colors[quad];
    return result;
}
float4 ps(V v) : SV_Target { return v.color; }
)";

ComPtr<ID3DBlob> compile(const char* entry, const char* profile) {
    ComPtr<ID3DBlob> code, messages;
    HRESULT hr = D3DCompile(shader, sizeof(shader) - 1, nullptr, nullptr, nullptr, entry,
                            profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &messages);
    if (FAILED(hr) && messages) std::cerr << static_cast<const char*>(messages->GetBufferPointer());
    check(hr, entry);
    return code;
}

ComPtr<ID3D12Resource> make_resource(ID3D12Device* device, D3D12_HEAP_TYPE heapType,
    const D3D12_RESOURCE_DESC& desc, D3D12_RESOURCE_STATES initial, const D3D12_CLEAR_VALUE* clear = nullptr) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = heapType;
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    ComPtr<ID3D12Resource> resource;
    check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, initial,
        clear, IID_PPV_ARGS(&resource)), "CreateCommittedResource");
    return resource;
}

ComPtr<ID3D12DescriptorHeap> descriptors(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type, UINT count) {
    D3D12_DESCRIPTOR_HEAP_DESC desc{};
    desc.Type = type;
    desc.NumDescriptors = count;
    ComPtr<ID3D12DescriptorHeap> heap;
    check(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap)), "CreateDescriptorHeap");
    return heap;
}

void transition(ID3D12GraphicsCommandList* cmd, ID3D12Resource* texture,
                D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {texture, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
    cmd->ResourceBarrier(1, &barrier);
}

struct Pipeline {
    ComPtr<ID3D12RootSignature> signature;
    ComPtr<ID3D12PipelineState> state;
    explicit Pipeline(ID3D12Device* device) {
        D3D12_ROOT_PARAMETER param{};
        param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param.Constants.Num32BitValues = 2;
        param.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        D3D12_ROOT_SIGNATURE_DESC root{};
        root.NumParameters = 1;
        root.pParameters = &param;
        ComPtr<ID3DBlob> encoded;
        check(D3D12SerializeRootSignature(&root, D3D_ROOT_SIGNATURE_VERSION_1, &encoded, nullptr), "SerializeRootSignature");
        check(device->CreateRootSignature(0, encoded->GetBufferPointer(), encoded->GetBufferSize(),
            IID_PPV_ARGS(&signature)), "CreateRootSignature");
        auto vs = compile("vs", "vs_5_0"), ps = compile("ps", "ps_5_0");
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.pRootSignature = signature.Get();
        pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
        pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
        auto& blend = pso.BlendState.RenderTarget[0];
        blend.SrcBlend = blend.SrcBlendAlpha = D3D12_BLEND_ONE;
        blend.DestBlend = blend.DestBlendAlpha = D3D12_BLEND_ZERO;
        blend.BlendOp = blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.LogicOp = D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pso.RasterizerState.DepthClipEnable = TRUE;
        pso.DepthStencilState.DepthEnable = TRUE;
        pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        pso.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = colorFormat;
        pso.DSVFormat = depthFormat;
        pso.SampleMask = UINT_MAX;
        pso.SampleDesc.Count = 1;
        check(device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&state)), "CreateGraphicsPipelineState");
    }
};

struct Measurements {
    float nearCenter{}, farCenter{};
    UINT yellowPixels{};
};

void expect_rejection(const flvr::StereoPair& pair, ID3D12CommandQueue* queue, const char* reason) {
    try {
        flvr::validate_pair(pair, queue);
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error(reason);
}

Measurements measure(ID3D12Resource* readback, const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& layout) {
    const SIZE_T bytes = SIZE_T(layout.Footprint.RowPitch) * height;
    D3D12_RANGE read{SIZE_T(layout.Offset), SIZE_T(layout.Offset) + bytes};
    void* data{};
    check(readback->Map(0, &read, &data), "Map");
    const auto* first = static_cast<const uint8_t*>(data) + layout.Offset;
    UINT nearMin = width, nearMax = 0, farMin = width, farMax = 0, yellow = 0;
    for (UINT y = 0; y < height; ++y) {
        const auto* row = first + y * layout.Footprint.RowPitch;
        for (UINT x = 0; x < width; ++x) {
            const auto* pixel = row + 4u * x;
            const bool red = pixel[0] == 255, green = pixel[1] == 255;
            if (red && green && pixel[2] == 0) ++yellow;
            if (y == height / 2 && red && !green) {
                nearMin = std::min(nearMin, x); nearMax = std::max(nearMax, x);
            }
            // Scan above the occluder so both edges of the far wall are visible.
            if (y == 110 && green && !red) {
                farMin = std::min(farMin, x); farMax = std::max(farMax, x);
            }
        }
    }
    D3D12_RANGE written{0, 0};
    readback->Unmap(0, &written);
    if (nearMin >= nearMax || farMin >= farMax) throw std::runtime_error("Missing test geometry in readback");
    return {0.5f * (nearMax + nearMin), 0.5f * (farMax + farMin), yellow};
}
} // namespace

int main() try {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1");
    check(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)), "EnumWarpAdapter");
    check(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)), "D3D12CreateDevice(WARP)");
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    check(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)), "CreateCommandQueue");
    check(device->CreateCommandAllocator(queueDesc.Type, IID_PPV_ARGS(&allocator)), "CreateCommandAllocator");
    Pipeline pipeline(device.Get());
    check(device->CreateCommandList(0, queueDesc.Type, allocator.Get(), pipeline.state.Get(),
        IID_PPV_ARGS(&cmd)), "CreateCommandList");
    auto rtvHeap = descriptors(device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2);
    auto dsvHeap = descriptors(device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1);
    auto rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    const auto dsv = dsvHeap->GetCPUDescriptorHandleForHeapStart();
    const UINT stride = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_RESOURCE_DESC surface{};
    surface.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    surface.Width = width;
    surface.Height = height;
    surface.MipLevels = surface.DepthOrArraySize = surface.SampleDesc.Count = 1;
    surface.Format = depthFormat;
    surface.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    D3D12_CLEAR_VALUE clearDepth{};
    clearDepth.Format = depthFormat;
    clearDepth.DepthStencil.Depth = 1.f;
    auto depth = make_resource(device.Get(), D3D12_HEAP_TYPE_DEFAULT, surface, D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearDepth);
    device->CreateDepthStencilView(depth.Get(), nullptr, dsv);
    surface.Format = colorFormat;
    surface.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
    UINT64 totalBytes{};
    device->GetCopyableFootprints(&surface, 0, 1, 0, &layout, nullptr, nullptr, &totalBytes);
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = totalBytes;
    buffer.Height = buffer.MipLevels = buffer.DepthOrArraySize = buffer.SampleDesc.Count = 1;
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    std::array<ComPtr<ID3D12Resource>, 2> textures, readbacks;
    constexpr uint64_t tick = 17;
    constexpr float sceneX = (tick % 64) * 0.0001f;
    constexpr float eyeX[] = {-.032f, .032f};
    const D3D12_VIEWPORT viewport{0.f, 0.f, float(width), float(height), 0.f, 1.f};
    const D3D12_RECT scissor{0, 0, width, height};
    cmd->SetGraphicsRootSignature(pipeline.signature.Get());
    cmd->RSSetViewports(1, &viewport);
    cmd->RSSetScissorRects(1, &scissor);
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (UINT i = 0; i < 2; ++i) {
        textures[i] = make_resource(device.Get(), D3D12_HEAP_TYPE_DEFAULT, surface, D3D12_RESOURCE_STATE_RENDER_TARGET);
        readbacks[i] = make_resource(device.Get(), D3D12_HEAP_TYPE_READBACK, buffer, D3D12_RESOURCE_STATE_COPY_DEST);
        device->CreateRenderTargetView(textures[i].Get(), nullptr, rtv);
        cmd->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        const float black[] = {0, 0, 0, 1};
        cmd->ClearRenderTargetView(rtv, black, 0, nullptr);
        cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);
        float view[] = {eyeX[i], sceneX};
        cmd->SetGraphicsRoot32BitConstants(0, 2, view, 0);
        cmd->DrawInstanced(18, 1, 0, 0);
        transition(cmd.Get(), textures[i].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = readbacks[i].Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.PlacedFootprint = layout;
        src.pResource = textures[i].Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        transition(cmd.Get(), textures[i].Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        rtv.ptr += stride;
    }
    check(cmd->Close(), "Close");
    ID3D12CommandList* submitted[] = {cmd.Get()};
    queue->ExecuteCommandLists(1, submitted);
    ComPtr<ID3D12Fence> fence;
    check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "CreateFence");
    check(queue->Signal(fence.Get(), 1), "Signal");
    check(fence->SetEventOnCompletion(1, nullptr), "Wait for readbacks");
    check(device->GetDeviceRemovedReason(), "WARP device status");
    const flvr::StereoPair pair{{textures[0].Get(), tick}, {textures[1].Get(), tick}};
    flvr::validate_pair(pair, queue.Get());
    expect_rejection({pair.left, pair.left}, queue.Get(), "Validator accepted a duplicated eye surface");
    expect_rejection({pair.left, {pair.right.texture, tick + 1}}, queue.Get(), "Validator accepted mixed frame ticks");
    const auto left = measure(readbacks[0].Get(), layout);
    const auto right = measure(readbacks[1].Get(), layout);
    const float nearDisparity = left.nearCenter - right.nearCenter;
    const float farDisparity = left.farCenter - right.farCenter;
    std::cout << "WARP tick " << tick << ", near/far disparity " << nearDisparity << "/" << farDisparity
              << " px, visible marker pixels L/R " << left.yellowPixels << "/" << right.yellowPixels << "\n";
    // f = width / 2 pixels, disparity = focal length * eye separation / depth.
    if (std::abs(nearDisparity - 16.384f) > 1.f || std::abs(farDisparity - 4.096f) > 1.f ||
        left.yellowPixels != 0 || right.yellowPixels < 8) throw std::runtime_error("Stereo readback geometry mismatch");
    std::cout << "PASS: two depth-tested views of a single simulated frame; duplicate and mixed-tick pairs rejected.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
}
