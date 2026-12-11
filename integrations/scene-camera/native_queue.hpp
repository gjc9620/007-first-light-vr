// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <stdexcept>

namespace flvr::gpu {
inline Microsoft::WRL::ComPtr<ID3D12CommandQueue> native_direct_queue(IUnknown* published) {
    using Microsoft::WRL::ComPtr;
    if(!published)throw std::invalid_argument("No source graphics queue");
    // NVIDIA Streamline Programming Guide, section 5.3. Query only this exact
    // engine queue; never create
    // a second queue for operations that must follow the game's color writes.
    constexpr GUID retrieveBase={0xadec44e2,0x61f0,0x45c3,{0xad,0x9f,0x1b,0x37,0x37,0x92,0x84,0xff}};
    ComPtr<IUnknown> base;
    HRESULT hr=published->QueryInterface(retrieveBase,reinterpret_cast<void**>(base.GetAddressOf()));
    ComPtr<ID3D12CommandQueue> queue;
    if(SUCCEEDED(hr) && base)hr=base.As(&queue);
    else hr=published->QueryInterface(IID_PPV_ARGS(&queue));
    if(FAILED(hr)||!queue||queue->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT)
        throw std::invalid_argument("Expected the engine's native Direct queue");
    return queue;
}
}
