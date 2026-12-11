// SPDX-License-Identifier: GPL-3.0-or-later
#include "retail_compatibility.hpp"
#include <array>
#include <cstdlib>
#include <iostream>

int wmain(int argc,wchar_t** argv) {
    static_assert(flvr::legacy_multiview_format == 0x253870c14ULL);
    constexpr std::array supported{std::uint64_t{0x3014},flvr::legacy_multiview_format};
    constexpr std::array<std::uint64_t,3> incompatible{0x3014,0x3870e00,0};
    if (!flvr::lists_multiview_format(supported) || flvr::lists_multiview_format(incompatible))
        return EXIT_FAILURE;
    // Every build can exercise the unsupported executable path against itself.
    if (flvr::inspect_retail(argv[0]) != flvr::NativeCompatibility::UnrecognizedBuild)
        return EXIT_FAILURE;
    if (argc == 1) return EXIT_SUCCESS;
    if (argc != 2 || flvr::inspect_retail(argv[1]) != flvr::NativeCompatibility::MissingRenderFormat) {
        std::cerr << "The supplied image did not match the measured Retail build and its format table.\n";
        return EXIT_FAILURE;
    }
    std::cout << "Verified Retail 1.4.0.0 SHA-256. Legacy multiview key 0x253870C14 is absent from all 44 formats.\n";
    return EXIT_SUCCESS;
}
