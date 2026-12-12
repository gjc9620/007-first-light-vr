#pragma once
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cstdint>
#include <memory>
#include <string>

namespace flvr::theatre {
using Microsoft::WRL::ComPtr;
struct Endpoint {
    DWORD producerPid{};
    std::wstring generation;
};
Endpoint new_endpoint();

// One render-thread producer, one overlay-process consumer. A new generation is
// required on resize, format change, device reset or consumer restart.
class Producer {
public:
    Producer(Endpoint, ID3D12CommandQueue* nativeDirectQueue, UINT width, UINT height, DXGI_FORMAT format);
    ~Producer();
    Producer(const Producer&)=delete;
    bool offer_present(IDXGISwapChain3* nativeSwap, DXGI_COLOR_SPACE_TYPE activeSpace, uint64_t serial);
    // Source is on the producer queue in PRESENT, and is returned to PRESENT.
    bool offer(ID3D12Resource* nativeSource, uint64_t serial);
    void deactivate();
    bool drained() const;
    void retire(); // Outside Present, before ResizeBuffers or detaching the SDK.
private:
    bool copy(ID3D12Resource* nativeSource, uint64_t serial, bool retainSource);
    struct Impl; std::unique_ptr<Impl> impl;
};

struct Frame {
    ComPtr<ID3D11Texture2D> texture;
    uint64_t serial{};
    // Retain this lease while an overlay references the image.
    std::shared_ptr<void> lease;
};
class Consumer {
public:
    Consumer(Endpoint, ID3D11Device* overlayDevice);
    ~Consumer();
    Consumer(const Consumer&)=delete;
    // Only returns completed copies. An empty frame means no newer displayable image.
    Frame poll();
    bool retired() const;
private:
    struct Impl; std::unique_ptr<Impl> impl;
};
}
