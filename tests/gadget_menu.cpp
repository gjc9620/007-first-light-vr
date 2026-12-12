// SPDX-License-Identifier: GPL-3.0-or-later
#include "../integrations/scene-camera/gadget_menu.hpp"
#include <Windows.h>
#include <array>
#include <cstdio>

int main() {
    using namespace flvr::retail;
    struct Menu { std::byte pad[0x18]{}; std::uint8_t open{}; std::byte rest[0x4f]{}; int type{}; };
    struct Manager { std::byte pad[0x18]{}; MenuRange registered{}; } manager;
    static_assert(offsetof(Menu,type)==0x68 && offsetof(Manager,registered)==0x18);
    Menu overlay{},gadget{};overlay.type=12;overlay.open=1;gadget.type=7;
    std::array<std::uint32_t,3> metadata{2,4,9};
    const auto ref=[](auto& value,unsigned slot,unsigned generation){
        auto address=reinterpret_cast<std::uintptr_t>(&value);
        return MenuRef{address,slot,generation,address};
    };
    MenuRef managerRef=ref(manager,0,2);
    std::array entries{ref(overlay,1,4),ref(gadget,2,9)};
    const auto address=reinterpret_cast<std::uintptr_t>(entries.data());
    manager.registered={address,address+sizeof(entries)};
    const auto read=[](const void* p,std::size_t offset,auto& out){
        SIZE_T size{};
        return p && ReadProcessMemory(GetCurrentProcess(),static_cast<const std::byte*>(p)+offset,&out,sizeof(out),&size) && size==sizeof(out);
    };
    const auto query=[&]{return gadget_menu_open(&managerRef,metadata.data(),read);};
    if(query())return 1;                           // Ordinary persistent HUD/tooltip.
    gadget.open=1;if(!query())return 2;
    gadget.open=0;if(query())return 3;              // Normal gameplay resumes.
    gadget.open=1;metadata[2]++;if(query())return 4; // Old registration after scene replacement.
    metadata[2]--;manager.registered.end--;if(query())return 5;
    manager.registered.end++;entries[1].interfaceAddress=1;if(query())return 6;
    entries[1]=ref(gadget,2,9);
    const auto replacement=[&](const void* p,std::size_t offset,auto& out){
        const bool ok=read(p,offset,out);
        if(p==&gadget && offset==0x18)manager.registered.end=manager.registered.begin;
        return ok;
    };
    if(gadget_menu_open(&managerRef,metadata.data(),replacement))return 7;
    if(gadget_menu_open(&managerRef,nullptr,read))return 8;
    std::puts("Validated closed/open/closed, ordinary HUD, replaced and unreadable menu registrations.");
}
