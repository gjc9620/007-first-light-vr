#include "pair_capture.hpp"
#include <wrl/client.h>
#include <wincodec.h>
#include <shlobj.h>
#include <array>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <vector>

namespace flvr {
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
namespace {
void checked(HRESULT result, const char* operation) {
    if (FAILED(result)) throw std::system_error(static_cast<int>(result),std::system_category(),operation);
}

struct Readback {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    std::array<ComPtr<ID3D12Resource>,2> eyes;
    ComPtr<ID3D12Resource> buffer;
    std::array<D3D12_PLACED_SUBRESOURCE_FOOTPRINT,2> layout{};
    UINT64 size{};
    void wait() const {
        checked(fence->SetEventOnCompletion(1,nullptr),"wait for screenshot copy");
        checked(device->GetDeviceRemovedReason(),"verify screenshot device");
    }
};

void encode_png(IWICImagingFactory* factory, const fs::path& file,
                const D3D12_SUBRESOURCE_FOOTPRINT& footprint, const BYTE* image, bool bgra) {
    ComPtr<IWICStream> stream;
    checked(factory->CreateStream(&stream),"create PNG stream");
    checked(stream->InitializeFromFilename(file.c_str(),GENERIC_WRITE),"open screenshot PNG");
    ComPtr<IWICBitmapEncoder> encoder;
    checked(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder),"create PNG encoder");
    checked(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache),"initialize PNG encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    checked(encoder->CreateNewFrame(&frame,nullptr),"create PNG frame");
    checked(frame->Initialize(nullptr),"initialize PNG frame");
    checked(frame->SetSize(footprint.Width,footprint.Height),"set PNG dimensions");
    auto format = GUID_WICPixelFormat32bppBGRA;
    checked(frame->SetPixelFormat(&format),"set lossless BGRA format");
    if (!IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA))
        throw std::runtime_error("PNG encoder did not accept straight BGRA");
    const UINT bytes = footprint.Width * 4;
    std::vector<BYTE> converted(bgra ? 0 : bytes);
    for (UINT y = 0; y < footprint.Height; ++y) {
        const BYTE* row = image + size_t(y) * footprint.RowPitch;
        if (!bgra) {
            for (UINT x = 0; x < bytes; x += 4) {
                converted[x] = row[x+2]; converted[x+1] = row[x+1];
                converted[x+2] = row[x]; converted[x+3] = row[x+3];
            }
            row = converted.data();
        }
        checked(frame->WritePixels(1,bytes,bytes,const_cast<BYTE*>(row)),"write PNG scanline");
    }
    checked(frame->Commit(),"commit PNG frame");
    checked(encoder->Commit(),"commit PNG file");
}

struct StagingDirectory {
    fs::path path;
    bool published{};
    explicit StagingDirectory(fs::path name) : path(std::move(name)) {
        if (!fs::create_directory(path)) throw std::runtime_error("Screenshot staging path already exists");
    }
    ~StagingDirectory() {
        if (published) return;
        std::error_code ec;
        for (const auto file : {L"left.png",L"right.png",L"frame.json"}) fs::remove(path/file,ec);
        fs::remove(path,ec);
    }
};

fs::path save(Readback& copy, uint64_t serial, int slot, const fs::path& folder,
              std::optional<PairObservation> observation) {
    copy.wait();
    const auto apartment = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if (apartment != RPC_E_CHANGED_MODE) checked(apartment,"initialize screenshot worker COM");
    struct ComCleanup { bool owned; ~ComCleanup() { if (owned) CoUninitialize(); } } cleanup{SUCCEEDED(apartment)};
    ComPtr<IWICImagingFactory> wic;
    checked(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)),"open WIC");
    GUID id{};
    checked(CoCreateGuid(&id),"create screenshot identifier");
    wchar_t suffix[40]{};
    if (!StringFromGUID2(id,suffix,40)) throw std::runtime_error("Could not format screenshot identifier");
    const auto basename = L"pair-" + std::to_wstring(serial) + L"-" + suffix;
    fs::create_directories(folder);
    StagingDirectory stage(folder/(L"." + basename + L".partial"));
    const auto output = folder/basename;
    const auto format = copy.layout[0].Footprint.Format;
    const bool bgra = format == DXGI_FORMAT_B8G8R8A8_UNORM || format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    D3D12_RANGE range{0,static_cast<SIZE_T>(copy.size)};
    void* mapped{};
    checked(copy.buffer->Map(0,&range,&mapped),"map screenshot pixels");
    {
        struct Unmap {
            ID3D12Resource* buffer;
            ~Unmap() { const D3D12_RANGE none{}; buffer->Unmap(0,&none); }
        } unmap{copy.buffer.Get()};
        for (int eye = 0; eye < 2; ++eye) {
            const auto& layout = copy.layout[eye];
            encode_png(wic.Get(),stage.path/(eye ? L"right.png" : L"left.png"),layout.Footprint,
                       static_cast<const BYTE*>(mapped) + layout.Offset,bgra);
        }
    }
    {
        std::ofstream json;
        json.exceptions(std::ios::failbit | std::ios::badbit);
        json.open(stage.path/L"frame.json",std::ios::binary);
        json << "{\n  \"submissionSerial\": " << serial << ",\n  \"sourceBufferSlot\": " << slot;
        if (observation) {
            json << ",\n  \"gameUpdateAtBufferObservation\": " << observation->advancingGameUpdate
                 << ",\n  \"cameraBaselineMm\": " << observation->cameraBaselineMm;
        }
        json << ",\n  \"width\": " << copy.layout[0].Footprint.Width
             << ",\n  \"height\": " << copy.layout[0].Footprint.Height
             << ",\n  \"sourceDxgiFormat\": " << static_cast<unsigned>(format)
             << ",\n  \"submittedColorSpace\": \"OpenVR ColorSpace_Gamma\""
             << ",\n  \"left\": \"left.png\",\n  \"right\": \"right.png\"\n}\n";
        json.close();
    }
    if (!MoveFileExW(stage.path.c_str(),output.c_str(),MOVEFILE_WRITE_THROUGH))
        throw std::system_error(static_cast<int>(GetLastError()),std::system_category(),"publish screenshot pair");
    stage.published = true;
    return output;
}
} // namespace

fs::path private_capture_folder() {
    PWSTR path{};
    checked(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path),"find Local AppData");
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> memory(path,CoTaskMemFree);
    return fs::path(path)/L"FirstLightVR"/L"captures";
}

std::future<fs::path> capture_submitted_pair(const StereoPair& pair, ID3D12CommandQueue* queue,
                                             int sourceSlot, fs::path folder, std::optional<PairObservation> observation) {
    validate_pair(pair,queue);
    const auto desc = pair.left.texture->GetDesc();
    if (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM && desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB &&
        desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM && desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)
        throw std::runtime_error("Pair capture requires 8-bit RGBA or BGRA");
    auto copy = std::make_shared<Readback>();
    copy->queue = queue;
    copy->eyes = {pair.left.texture,pair.right.texture};
    checked(queue->GetDevice(IID_PPV_ARGS(&copy->device)),"get screenshot device");
    auto device = copy->device.Get();
    UINT64 eyeBytes{};
    device->GetCopyableFootprints(&desc,0,1,0,&copy->layout[0],nullptr,nullptr,&eyeBytes);
    constexpr UINT64 alignment = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
    const auto second = (eyeBytes + alignment - 1) & ~(alignment - 1);
    copy->layout[1] = copy->layout[0];
    copy->layout[1].Offset = second;
    copy->size = second + eyeBytes;
    const auto node = queue->GetDesc().NodeMask;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    heap.CreationNodeMask = heap.VisibleNodeMask = node ? node : 1;
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = copy->size;
    buffer.Height = buffer.DepthOrArraySize = buffer.MipLevels = buffer.SampleDesc.Count = 1;
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    checked(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_COPY_DEST,
                                            nullptr,IID_PPV_ARGS(&copy->buffer)),"create screenshot readback");
    checked(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&copy->allocator)),
            "create screenshot allocator");
    checked(device->CreateCommandList(node,D3D12_COMMAND_LIST_TYPE_DIRECT,copy->allocator.Get(),nullptr,
                                      IID_PPV_ARGS(&copy->list)),"create screenshot command list");
    checked(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&copy->fence)),"create screenshot fence");
    for (int i = 0; i < 2; ++i) {
        auto image = copy->eyes[i].Get();
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition = {image,0,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE};
        copy->list->ResourceBarrier(1,&barrier);
        D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
        src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        src.pResource = image;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.pResource = copy->buffer.Get();
        dst.PlacedFootprint = copy->layout[i];
        copy->list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
        copy->list->ResourceBarrier(1,&barrier);
    }
    checked(copy->list->Close(),"close screenshot command list");
    ID3D12CommandList* lists[]{copy->list.Get()};
    queue->ExecuteCommandLists(1,lists);
    checked(queue->Signal(copy->fence.Get(),1),"signal screenshot copy");
    try {
        return std::async(std::launch::async,[copy,serial=pair.left.tick,sourceSlot,folder=std::move(folder),observation] {
            return save(*copy,serial,sourceSlot,folder,observation);
        });
    } catch (...) {
        // If Windows declines to start the worker, keep GPU objects alive until
        // the copy finishes before reporting this individual request's failure.
        copy->wait();
        throw;
    }
}
} // namespace flvr
