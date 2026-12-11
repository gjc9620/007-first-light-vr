// SPDX-License-Identifier: GPL-3.0-or-later
#include "retail_compatibility.hpp"
#include <Windows.h>
#include <wincrypt.h>
#include <array>
#include <cstring>

namespace flvr {
NativeCompatibility inspect_retail(const wchar_t* executable) {
    HANDLE file = CreateFileW(executable,GENERIC_READ,FILE_SHARE_READ | FILE_SHARE_DELETE,
                              nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file == INVALID_HANDLE_VALUE) return NativeCompatibility::UnrecognizedBuild;
    LARGE_INTEGER size{};
    HANDLE mapping{};
    if (GetFileSizeEx(file,&size) && size.QuadPart == 66096008)
        mapping = CreateFileMappingW(file,nullptr,PAGE_READONLY,0,0,nullptr);
    CloseHandle(file);
    if (!mapping) return NativeCompatibility::UnrecognizedBuild;
    auto bytes = static_cast<const BYTE*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,0));
    std::array<BYTE,32> digest{};
    DWORD count = static_cast<DWORD>(digest.size());
    constexpr std::array<BYTE,32> retail{0xf1,0xfe,0xa9,0xff,0x7b,0xb4,0xf5,0xb8,
        0xe3,0x74,0xe6,0x88,0xb2,0x4a,0x66,0xca,0xb4,0x65,0x5e,0x4a,0xcd,0xc3,0xc8,0x6b,
        0xca,0x42,0x05,0xe4,0xb0,0xc2,0x10,0x6b};
    auto result = NativeCompatibility::UnrecognizedBuild;
    if (bytes && CryptHashCertificate2(L"SHA256",0,nullptr,bytes,
        static_cast<DWORD>(size.QuadPart),digest.data(),&count) && count == digest.size() && digest == retail) {
        // Same .rdata table scanned by Retail at 0xD2DFEC..0xD2E00C.
        // RVA [0x2C487F0, 0x2C48950) maps to file offset 0x2C46DF0.
        std::array<std::uint64_t,44> formats{};
        std::memcpy(formats.data(),bytes + 0x2c46df0,sizeof(formats));
        result = lists_multiview_format(formats) ? NativeCompatibility::RenderFormatListed :
                                                  NativeCompatibility::MissingRenderFormat;
    }
    if (bytes) UnmapViewOfFile(bytes);
    CloseHandle(mapping);
    return result;
}
}
