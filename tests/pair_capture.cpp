// Offscreen WARP input made from arithmetic pixel patterns. No game or headset.
#include "pair_capture.hpp"
#include <dxgi1_4.h>
#include <d3d12sdklayers.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <array>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT width = 67, height = 9;
using Pixel = std::array<BYTE,4>;

void check(HRESULT hr) {
    if (FAILED(hr)) throw std::system_error(static_cast<int>(hr),std::system_category());
}
Pixel expected(UINT eye, UINT x, UINT y) {
    return {BYTE(x*3 + eye*61), BYTE(y*19 + eye*17), BYTE(253-x-y-eye*3), BYTE(5*x+9*y+eye)};
}

void inspect(IWICImagingFactory* wic, const fs::path& file, UINT eye) {
    ComPtr<IWICBitmapDecoder> decoder;
    check(wic->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder));
    ComPtr<IWICBitmapFrameDecode> frame;
    check(decoder->GetFrame(0,&frame));
    UINT w{}, h{};
    check(frame->GetSize(&w,&h));
    if (w != width || h != height) throw std::runtime_error("Wrong PNG dimensions");
    ComPtr<IWICFormatConverter> rgba;
    check(wic->CreateFormatConverter(&rgba));
    check(rgba->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,
                           nullptr,0,WICBitmapPaletteTypeCustom));
    std::vector<Pixel> pixels(w*h);
    check(rgba->CopyPixels(nullptr,w*4,w*h*4,reinterpret_cast<BYTE*>(pixels.data())));
    for (UINT y = 0; y < h; ++y) {
        for (UINT x = 0; x < w; ++x) {
            if (pixels[y*w+x] != expected(eye,x,y)) throw std::runtime_error("Lossless left/right pixel mismatch");
        }
    }
}

void exercise(ID3D12Device* device, ID3D12CommandQueue* queue, IWICImagingFactory* wic,
              const fs::path& root, DXGI_FORMAT format, uint64_t serial) {
    D3D12_RESOURCE_DESC surface{};
    surface.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    surface.Width = width;
    surface.Height = height;
    surface.DepthOrArraySize = surface.MipLevels = surface.SampleDesc.Count = 1;
    surface.Format = format;
    D3D12_HEAP_PROPERTIES heap{};
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    std::array<ComPtr<ID3D12Resource>,2> eyes;
    for (auto& eye : eyes) {
        check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&surface,D3D12_RESOURCE_STATE_COPY_DEST,
                                              nullptr,IID_PPV_ARGS(&eye)));
    }
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 eyeBytes{};
    device->GetCopyableFootprints(&surface,0,1,0,&footprint,nullptr,nullptr,&eyeBytes);
    if (footprint.Footprint.RowPitch == width*4) throw std::runtime_error("Test requires a padded row");
    const UINT64 stride = (eyeBytes + 511) & ~UINT64(511);
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = 2*stride;
    buffer.Height = buffer.DepthOrArraySize = buffer.MipLevels = buffer.SampleDesc.Count = 1;
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    ComPtr<ID3D12Resource> upload;
    check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_GENERIC_READ,
                                          nullptr,IID_PPV_ARGS(&upload)));
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));
    check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list)));
    BYTE* memory{};
    D3D12_RANGE none{};
    check(upload->Map(0,&none,reinterpret_cast<void**>(&memory)));
    for (UINT eye = 0; eye < 2; ++eye) {
        footprint.Offset = eye * stride;
        for (UINT y = 0; y < height; ++y) {
            auto row = reinterpret_cast<Pixel*>(memory + footprint.Offset + y*footprint.Footprint.RowPitch);
            for (UINT x = 0; x < width; ++x) {
                auto pixel = expected(eye,x,y);
                if (format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) std::swap(pixel[0],pixel[2]);
                row[x] = pixel;
            }
        }
        D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = footprint;
        src.pResource = upload.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.pResource = eyes[eye].Get();
        list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition = {eyes[eye].Get(),0,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
        list->ResourceBarrier(1,&barrier);
    }
    upload->Unmap(0,nullptr);
    check(list->Close());
    ID3D12CommandList* lists[]{list.Get()};
    queue->ExecuteCommandLists(1,lists);
    flvr::StereoPair pair{{eyes[0].Get(),serial},{eyes[1].Get(),serial}};
    bool rejected = false;
    const auto blocker = root/L"regular-file";
    std::ofstream(blocker,std::ios::binary) << "test";
    try { flvr::capture_submitted_pair(pair,queue,1,blocker).get(); }
    catch (const std::exception&) { rejected = true; }
    if (!rejected || fs::file_size(blocker) != 4) throw std::runtime_error("Did not isolate a write failure");
    fs::remove(blocker);
    const auto path = flvr::capture_submitted_pair(pair,queue,1,root,flvr::PairObservation{42,63.5f}).get();
    inspect(wic,path/L"left.png",0);
    inspect(wic,path/L"right.png",1);
    std::ifstream input(path/L"frame.json",std::ios::binary);
    const std::string json{std::istreambuf_iterator<char>{input},std::istreambuf_iterator<char>{}};
    input.close();
    for (const auto& field : {std::string("\"submissionSerial\": ") + std::to_string(serial),
            std::string("\"gameUpdateAtBufferObservation\": 42"),std::string("\"cameraBaselineMm\": 63.5"),
            std::string("\"width\": 67"),std::string("\"height\": 9"),std::string("\"sourceBufferSlot\": 1"),
            std::string("\"left\": \"left.png\""),std::string("\"right\": \"right.png\"")}) {
        if (json.find(field) == std::string::npos) throw std::runtime_error("Capture metadata mismatch");
    }
    for (const auto& entry : fs::directory_iterator(root)) {
        if (entry.path().filename().wstring().starts_with(L".")) throw std::runtime_error("Staging folder left behind");
    }
    for (const auto file : {L"left.png",L"right.png",L"frame.json"}) fs::remove(path/file);
    fs::remove(path);
}
}

int main() try {
    check(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
    struct ComCleanup { ~ComCleanup() { CoUninitialize(); } } cleanup;
    ComPtr<ID3D12Debug> debug;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) debug->EnableDebugLayer();
    ComPtr<IDXGIFactory4> dxgi;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    check(CreateDXGIFactory1(IID_PPV_ARGS(&dxgi)));
    check(dxgi->EnumWarpAdapter(IID_PPV_ARGS(&warp)));
    check(D3D12CreateDevice(warp.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)));
    D3D12_COMMAND_QUEUE_DESC desc{};
    desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    check(device->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue)));
    ComPtr<IWICImagingFactory> wic;
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
    GUID id{}; check(CoCreateGuid(&id));
    wchar_t token[40]{}; StringFromGUID2(id,token,40);
    const auto folder = fs::current_path()/(std::wstring(L"FirstLightVR-WARP-test-") + token);
    fs::create_directory(folder);
    exercise(device.Get(),queue.Get(),wic.Get(),folder,DXGI_FORMAT_R8G8B8A8_UNORM,47);
    exercise(device.Get(),queue.Get(),wic.Get(),folder,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,48);
    fs::remove(folder);
    ComPtr<ID3D12InfoQueue> messages;
    if (SUCCEEDED(device.As(&messages))) {
        for (UINT64 i = 0; i < messages->GetNumStoredMessagesAllowedByRetrievalFilter(); ++i) {
            SIZE_T size{}; check(messages->GetMessage(i,nullptr,&size));
            std::vector<BYTE> data(size);
            auto* message = reinterpret_cast<D3D12_MESSAGE*>(data.data());
            check(messages->GetMessage(i,message,&size));
            if (message->Severity <= D3D12_MESSAGE_SEVERITY_ERROR) throw std::runtime_error(message->pDescription);
        }
    }
    std::cout << "WARP: both 67x9 RGBA/BGRA PNG pairs preserve all pixels including alpha, padded rows, "
                 "eye order and submission metadata. Write failure followed by successful reuse.\n";
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
