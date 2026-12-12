// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <stdexcept>
#include <string>
#include <string_view>

namespace flvr::eye_shaders {
enum class Stage { vertex, pixel, compute };

// Shared by the offline compiler and standalone tools. A null filename and
// the original compiler switches preserve the previous in-memory compilation.
inline Microsoft::WRL::ComPtr<ID3DBlob> compile(std::string_view source,Stage stage) {
    const bool vertex=stage==Stage::vertex,compute=stage==Stage::compute;
    const auto entry=compute?"cs":vertex?"vs":"ps";
    const auto profile=compute?"cs_5_0":vertex?"vs_5_0":"ps_5_0";
    const UINT flags=D3DCOMPILE_ENABLE_STRICTNESS|(compute?D3DCOMPILE_OPTIMIZATION_LEVEL3:0u);
    Microsoft::WRL::ComPtr<ID3DBlob> bytecode,errors;
    const HRESULT hr=D3DCompile(source.data(),source.size(),nullptr,nullptr,nullptr,
        entry,profile,flags,0,&bytecode,&errors);
    if(FAILED(hr)){
        if(errors)throw std::runtime_error(static_cast<const char*>(errors->GetBufferPointer()));
        throw std::runtime_error("Could not compile eye shader, HRESULT "+std::to_string(hr));
    }
    return bytecode;
}
}
