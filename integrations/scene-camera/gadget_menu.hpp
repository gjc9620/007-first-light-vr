// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

namespace flvr::retail {
inline constexpr std::size_t menuManagerRva=0x3f89010;

struct MenuRef {
    std::uintptr_t entity{};
    std::uint32_t slot{}, generation{};
    std::uintptr_t interfaceAddress{};
    bool operator==(const MenuRef&) const = default;
};
static_assert(sizeof(MenuRef)==24);
struct MenuRange {
    std::uintptr_t begin{},end{};
    bool operator==(const MenuRange&) const = default;
};

// Caller already verified Retail 1.4.0 and is in its main-thread update.
// Mirrors $menu.ismenuopen(7), including the game's first matching registration.
// No menu pointer or open state persists across updates or scene changes.
template<class Read>
bool gadget_menu_open(const void* managerReference,const void* slotMetadata,Read&& read) {
    if(!slotMetadata)return false;
    const auto current=[&](const MenuRef& ref){
        std::uint32_t value{};
        return ref.entity && ref.interfaceAddress
            && read(slotMetadata,std::size_t(ref.slot)*sizeof(value),value)
            && (value&0x7fffffffu)==ref.generation;
    };
    MenuRef manager{};
    MenuRange range{};
    if(!read(managerReference,0,manager)||!current(manager))return false;
    const auto* owner=reinterpret_cast<const void*>(manager.interfaceAddress);
    if(!read(owner,0x18,range)||!range.begin||range.end<range.begin)return false;
    const auto bytes=range.end-range.begin;
    // Retail's original menutype enum contains 21 values, including Invalid.
    if(bytes%sizeof(MenuRef) || bytes/sizeof(MenuRef)>128)return false;
    for(auto p=range.begin;p<range.end;p+=sizeof(MenuRef)){
        const auto* entry=reinterpret_cast<const void*>(p);
        MenuRef ref{};
        if(!read(entry,0,ref)||!current(ref))continue;
        const auto* menu=reinterpret_cast<const void*>(ref.interfaceAddress);
        std::int32_t type{};
        if(!read(menu,0x68,type)||type!=7)continue;
        std::uint8_t open{};
        if(!read(menu,0x18,open)||open!=1)return false;
        MenuRange checkRange{};
        MenuRef checkManager{},checkRef{};
        return read(entry,0,checkRef)&&checkRef==ref&&current(ref)
            &&read(owner,0x18,checkRange)&&checkRange==range
            &&read(managerReference,0,checkManager)&&checkManager==manager&&current(manager);
    }
    return false;
}
}
