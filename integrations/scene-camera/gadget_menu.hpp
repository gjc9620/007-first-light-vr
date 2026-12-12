// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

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
    const auto inspect=[&](const void* entry,const MenuRef& ref)->std::optional<bool>{
        if(!current(ref))return std::nullopt;
        const auto* menu=reinterpret_cast<const void*>(ref.interfaceAddress);
        std::int32_t type{};
        if(!read(menu,0x68,type)||type!=7)return std::nullopt;
        std::uint8_t open{};
        if(!read(menu,0x18,open)||open!=1)return false;
        MenuRange checkRange{};
        MenuRef checkManager{},checkRef{};
        return read(entry,0,checkRef)&&checkRef==ref&&current(ref)
            &&read(owner,0x18,checkRange)&&checkRange==range
            &&read(managerReference,0,checkManager)&&checkManager==manager&&current(manager);
    };
    // Read only whole groups inside the registered range. Keep checking entity
    // generations individually, and confirm an open match against its live entry.
    auto next=range.begin;
    const auto groups=[&](auto refs)->std::optional<bool>{
        while(range.end-next>=sizeof(refs)){
            const auto* first=reinterpret_cast<const void*>(next);
            const bool copied=refs.size()>1 && read(first,0,refs);
            for(auto& ref:refs){
                const auto* entry=reinterpret_cast<const void*>(next);
                next+=sizeof(MenuRef);
                // A failed group can contain both readable and unreadable entries.
                if(!copied && !read(entry,0,ref))continue;
                if(auto result=inspect(entry,ref))return result;
            }
        }
        return std::nullopt;
    };
    if(auto result=groups(std::array<MenuRef,16>{}))return *result;
    if(auto result=groups(std::array<MenuRef,4>{}))return *result;
    if(auto result=groups(std::array<MenuRef,1>{}))return *result;
    return false;
}
}
