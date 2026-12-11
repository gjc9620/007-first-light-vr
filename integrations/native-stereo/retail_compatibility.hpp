// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <span>

namespace flvr {
enum class NativeCompatibility { UnrecognizedBuild, MissingRenderFormat, RenderFormatListed };

// The render-device table encodes the depth format, followed by each color
// format in attachment order, using seven bits per DXGI_FORMAT value.
constexpr std::uint64_t legacy_multiview_format =
    20ULL | (24ULL << 7) | (28ULL << 14) | (28ULL << 21) | (37ULL << 28);

inline bool lists_multiview_format(std::span<const std::uint64_t> formats) {
    return std::find(formats.begin(),formats.end(),legacy_multiview_format) != formats.end();
}
NativeCompatibility inspect_retail(const wchar_t* executable);
}
