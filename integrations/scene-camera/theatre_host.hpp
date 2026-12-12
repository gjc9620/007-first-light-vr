// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>

namespace flvr::theatre {
struct HostFile {
    HANDLE file=INVALID_HANDLE_VALUE, map{};
    const BYTE* bytes{};
    ~HostFile(){if(bytes)UnmapViewOfFile(bytes);if(map)CloseHandle(map);if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
};
inline bool trusted_host_file(const wchar_t* filename){
    constexpr DWORD size=33089536, pathAt=0x8f1b40;
    constexpr char debugPath[]="/home/runner/work/ZKntSDK/ZKntSDK/_build/x64-Release-Cross/ZKntSdk/ZKntSdk.pdb";
    constexpr std::array<BYTE,32> pinned{0x98,0x9c,0xb5,0x77,0x4a,0x08,0x24,0xd6,0x61,0xdd,0xaa,0x68,0xf5,0x02,0x05,0xb7,
        0x3a,0xed,0xcc,0x8a,0xc8,0x08,0x9a,0x0f,0x67,0x94,0x06,0xe2,0xeb,0xd7,0xee,0xdf};
    HostFile target;
    target.file=CreateFileW(filename,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    LARGE_INTEGER length{};
    if(target.file==INVALID_HANDLE_VALUE||!GetFileSizeEx(target.file,&length)||length.QuadPart!=size)return false;
    target.map=CreateFileMappingW(target.file,nullptr,PAGE_READONLY,0,0,nullptr);
    if(!target.map)return false;
    target.bytes=static_cast<const BYTE*>(MapViewOfFile(target.map,FILE_MAP_READ,0,0,0));
    // CR changes this bounded CodeView debug path in its shadow DLL. The RSDS signature,
    // PDB GUID/age and every other byte of the loaded module's file remain covered.
    if(!target.bytes||std::memcmp(target.bytes+pathAt-24,"RSDS",4)!=0||
       !std::memchr(target.bytes+pathAt,0,sizeof(debugPath)))return false;
    HCRYPTPROV provider{};HCRYPTHASH hash{};
    if(!CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))return false;
    std::array<BYTE,32> actual{};DWORD n=actual.size();
    const bool ok=CryptCreateHash(provider,CALG_SHA_256,0,0,&hash) &&
        CryptHashData(hash,target.bytes,pathAt,0) &&
        CryptHashData(hash,reinterpret_cast<const BYTE*>(debugPath),sizeof(debugPath),0) &&
        CryptHashData(hash,target.bytes+pathAt+sizeof(debugPath),size-pathAt-sizeof(debugPath),0) &&
        CryptGetHashParam(hash,HP_HASHVAL,actual.data(),&n,0) && n==actual.size() && actual==pinned;
    if(hash)CryptDestroyHash(hash);CryptReleaseContext(provider,0);
    return ok;
}
inline HMODULE image_for_vtable(const void* object){
    if(!object)return nullptr;
    void* table{};SIZE_T received{};
    if(!ReadProcessMemory(GetCurrentProcess(),object,&table,sizeof(table),&received)||received!=sizeof(table)||!table)return nullptr;
    HMODULE module{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        static_cast<LPCWSTR>(table),&module))return nullptr;
    return module;
}
inline HMODULE trusted_sdk_host(const void* sdk){
    const auto module=image_for_vtable(sdk);
    wchar_t file[32768]{};const DWORD length=module?GetModuleFileNameW(module,file,32768):0;
    return length&&length<32768&&trusted_host_file(file)?module:nullptr;
}
}
