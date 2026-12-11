// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Glacier/ZEntity.hpp>
#include <Windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace flvr::offscreen {
// Retail's texture-destination class has its own serialization slot. Its
// screen-destination counterpart is a different class and is never changed.
struct Cursor { void* context; std::byte* next; };
using Serialize=void(__fastcall*)(void*,Cursor*);
inline Serialize original{};
inline void** slot{};
inline std::byte* imageBase{};
inline const char* failure="unavailable";
struct Owner {void* native{}; ZEntityRef entity{};};
inline std::array<Owner,2> owners{};
inline std::array<uint64_t,2> packets{};
inline std::mutex ownerLock;

inline bool bind(unsigned eye,const ZEntityRef& ref) {
    if(eye>=owners.size()||!ref || !imageBase)return false;
    auto registry=SDK()->Globals()->TypeRegistry;
    const auto type=registry&&*registry?(*registry)->GetTypeID("ZRenderDestinationTextureEntity"):nullptr;
    void* entity=type?ref.QueryInterface(type):nullptr;
    const auto vtable=imageBase+0x2e3ebc0;
    if(!entity || *static_cast<void**>(entity)!=vtable)return false;
    std::lock_guard lock(ownerLock);
    owners[eye]={entity,ref};packets[eye]=0;
    return true;
}
inline void reset() {std::lock_guard lock(ownerLock);owners={};packets={};}
inline auto counts() {std::lock_guard lock(ownerLock);return packets;}
inline void __fastcall serialize(void* self,Cursor* cursor) {
    auto* first=cursor?cursor->next:nullptr;
    original(self,cursor);
    if(!first||!cursor)return;
    const auto begin=reinterpret_cast<uintptr_t>(first),end=reinterpret_cast<uintptr_t>(cursor->next);
    if((begin&3)||end<begin||end-begin<0x30||end-begin>0x100000)return;
    std::lock_guard lock(ownerLock);
    for(unsigned i=0;i<owners.size();++i) {
        const auto& o=owners[i];
        if(o.native!=self || !o.entity) continue;
        auto* flags=reinterpret_cast<uint32_t*>(first+0x24);
        *flags|=0x800u;
        ++packets[i];return;
    }
}
// Only exchange the one validated data slot. Never replace any game code,
// copy a vtable, or override an already installed method belonging to another mod.
inline bool exchange_method(void** address,void* expected,void* wanted) {
    MEMORY_BASIC_INFORMATION page{};
    if(!VirtualQuery(address,&page,sizeof page)||page.AllocationBase!=imageBase||page.Type!=MEM_IMAGE ||
       page.State!=MEM_COMMIT||page.Protect!=PAGE_READONLY){failure="unexpected texture class table protection";return false;}
    DWORD previous{};
    if(!VirtualProtect(address,sizeof(void*),PAGE_READWRITE,&previous)) {failure="class table lock unavailable";return false;}
    void* found=InterlockedCompareExchangePointer(address,wanted,expected);
    DWORD unused{};const bool restored=VirtualProtect(address,sizeof(void*),previous,&unused)!=FALSE;
    if(!restored) {
        if(found==expected)InterlockedCompareExchangePointer(address,expected,wanted);
        VirtualProtect(address,sizeof(void*),previous,&unused);
        failure="could not restore class data protection";return false;
    }
    if(found!=expected){failure="texture serializer slot in use";return false;}
    return true;
}
inline bool install() {
    imageBase=reinterpret_cast<std::byte*>(GetModuleHandleW(nullptr));
    auto* table=reinterpret_cast<void**>(imageBase+0x2e3ebc0);
    auto* method=imageBase+0xc29240;
    constexpr std::array<unsigned char,14> bytes{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0x01,0x48};
    if(table[0]!=imageBase+0xc29290 || table[46]!=imageBase+0xc25a80 || table[47]!=method ||
       std::memcmp(method,bytes.data(),bytes.size())) {failure="texture serializer class contract differs";return false;}
    original=reinterpret_cast<Serialize>(method);
    // A render worker can fetch the address immediately before a hot unload.
    // Preserve that callable code for the process lifetime; reset() disables all
    // owned writes and close() immediately restores the original class method.
    HMODULE lifetime{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
         reinterpret_cast<LPCWSTR>(&serialize),&lifetime)){failure="could not preserve callback lifetime";return false;}
    if(!exchange_method(table+47,method,reinterpret_cast<void*>(&serialize)))return false;
    slot=table+47;return true;
}
inline void close() {
    reset();
    if(slot) {exchange_method(slot,reinterpret_cast<void*>(&serialize),reinterpret_cast<void*>(original));slot=nullptr;}
}
}
