// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <d3d12.h>

namespace flvr::eye_shaders {
struct Pair {
    D3D12_SHADER_BYTECODE vertex;
    D3D12_SHADER_BYTECODE pixel;
};
}

#ifdef FLVR_PRECOMPILED_EYE_SHADERS
#include <flvr_eye_bytecode.inl>
#else
#include "compile.hpp"
#include "sources.hpp"

namespace flvr::eye_shaders {
template <const auto& Text>
inline Pair fromSource() {
    static const auto vertex=compile(Text,Stage::vertex);
    static const auto pixel=compile(Text,Stage::pixel);
    return {{vertex->GetBufferPointer(),vertex->GetBufferSize()},
            {pixel->GetBufferPointer(),pixel->GetBufferSize()}};
}
inline Pair linearEye() { return fromSource<source::linearEye>(); }
inline Pair sourceWitness() { return fromSource<source::sourceWitness>(); }
inline Pair stereoExposure() { return fromSource<source::stereoExposure>(); }
inline D3D12_SHADER_BYTECODE screenMeter(){
    static const auto code=compile(source::screenMeter,Stage::compute);
    return {code->GetBufferPointer(),code->GetBufferSize()};
}
}
#endif
