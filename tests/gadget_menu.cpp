// SPDX-License-Identifier: GPL-3.0-or-later
#include "../integrations/scene-camera/gadget_menu.hpp"
#include <Windows.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <utility>

namespace {
using namespace flvr::retail;
struct FakeMenu {
    std::byte pad[0x18]{};
    std::uint8_t open{1};
    std::byte rest[0x4f]{};
    std::int32_t type{12};
};
struct FakeManager {
    std::byte pad[0x18]{};
    MenuRange registered{};
};
static_assert(offsetof(FakeMenu,type)==0x68 && offsetof(FakeManager,registered)==0x18);
struct Reads {unsigned total{},groups{},entries{};};
struct Registry {
    FakeManager manager;
    std::array<FakeMenu,128> menus;
    std::array<MenuRef,128> entries;
    std::array<std::uint32_t,129> metadata;
    MenuRef owner;
    Reads reads{};
    std::optional<size_t> unreadable;
    bool crossedEnd{};
    explicit Registry(size_t n){
        metadata.fill(1);
        auto m=reinterpret_cast<std::uintptr_t>(&manager);
        owner={m,128,1,m};
        for(unsigned i=0;i<entries.size();++i){
            auto p=reinterpret_cast<std::uintptr_t>(&menus[i]);
            entries[i]={p,i,1,p};
        }
        resize(n);
    }
    void resize(size_t n){
        auto p=reinterpret_cast<std::uintptr_t>(entries.data());
        manager.registered={p,p+n*sizeof(MenuRef)};
    }
    bool query(){
        reads={};crossedEnd=false;
        return gadget_menu_open(&owner,metadata.data(),[&](const void* base,std::size_t offset,auto& out){
            ++reads.total;
            const auto p=reinterpret_cast<std::uintptr_t>(base)+offset;
            const auto n=sizeof(out);
            const auto inside=[&](const auto& object){
                const auto start=reinterpret_cast<std::uintptr_t>(&object);
                return p>=start && n<=sizeof(object) && p-start<=sizeof(object)-n;
            };
            if(inside(entries)){
                if(n==sizeof(MenuRef))++reads.entries;
                else ++reads.groups;
                if(p+n>manager.registered.end){crossedEnd=true;return false;}
                if(unreadable){
                    const auto bad=reinterpret_cast<std::uintptr_t>(&entries[*unreadable]);
                    if(p<bad+sizeof(MenuRef) && p+n>bad){
                        // Model a failed bulk read whose output still contains partial data.
                        std::memcpy(&out,reinterpret_cast<const void*>(p),n/2);
                        return false;
                    }
                }
            }else if(!inside(menus)&&!inside(manager)&&!inside(owner)&&!inside(metadata))return false;
            std::memcpy(&out,reinterpret_cast<const void*>(p),n);
            return true;
        });
    }
};
void require(bool pass,const char* what){if(!pass)throw std::runtime_error(what);}
void batch_cases(){
    Registry r(80);
    r.menus[60].type=7; // Observed registration position in chapter 14.
    r.menus[60].open=0;
    require(!r.query(),"closed registration ignored");
    // Original scalar pass: 3 opening reads + 61 * (entry, generation, type) + 1 open flag.
    constexpr unsigned scalarClosed=3+61*3+1;
    const auto closed=r.reads;
    require(closed.total==scalarClosed-57 && closed.groups==4 && closed.entries==0,"unexpected closed scan cost");
    r.menus[60].open=1;
    require(r.query(),"open registration missed");
    const auto open=r.reads;
    require(open.total==closed.total+5 && open.groups==4 && open.entries==1,"open match not revalidated");
    r.menus[60].open=0;r.menus[61].type=7;r.menus[61].open=1;
    require(!r.query(),"later open registration overrode earlier closed registration");
    std::swap(r.entries[60],r.entries[61]);
    require(r.query(),"reordered registrations treated as cached");
    std::swap(r.entries[60],r.entries[61]);
    ++r.metadata[60];
    require(r.query(),"stale registration prevented next valid match");
    r.menus[61].open=2;
    require(!r.query(),"noncanonical open flag accepted");
    --r.metadata[60];r.menus[60].open=1;
    for(auto bad:{49u,61u}){
        r.unreadable=bad;
        require(r.query() && r.reads.entries>1,"unreadable neighbor hid valid menu");
    }
    r.unreadable=60;r.menus[61].open=1;
    require(r.query(),"unreadable earlier registration hid later open registration");
    r.menus[61].open=0;
    require(!r.query(),"partial block supplied an unreadable registration");
    for(auto n:{1u,3u,4u,5u,15u,16u,17u,31u,32u,127u,128u}){
        Registry tail(n);
        tail.menus[n-1].type=7;
        require(tail.query() && !tail.crossedEnd,"last registration missed or block read past its range");
        if(n>1){
            tail.unreadable=n-2;
            require(tail.query() && !tail.crossedEnd,"unreadable penultimate registration hid final entry");
        }
    }
    for(auto n:{0u,129u}){
        r.resize(n);
        require(!r.query() && !r.reads.entries && !r.reads.groups,"invalid range triggered registration reads");
    }
    std::printf("Mock index 60: closed %u -> %u reads; open %u -> %u.\n",
                scalarClosed,closed.total,scalarClosed+5,open.total);
}
}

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
    std::array longEntries{entries[0],entries[1],entries[0],entries[0]};
    const auto longAddress=reinterpret_cast<std::uintptr_t>(longEntries.data());
    manager.registered={longAddress,longAddress+sizeof(longEntries)};
    bool usedGroup=false;
    const auto changedEntry=[&](const void* p,std::size_t offset,auto& out){
        const bool ok=read(p,offset,out);
        if(p==longEntries.data() && sizeof(out)==sizeof(longEntries))usedGroup=true;
        if(p==&gadget && offset==0x18)longEntries[1]=longEntries[0];
        return ok;
    };
    if(gadget_menu_open(&managerRef,metadata.data(),changedEntry)||!usedGroup)return 9;
    try{batch_cases();}
    catch(const std::exception& ex){std::fprintf(stderr,"%s\n",ex.what());return 10;}
    std::puts("Validated closed/open/closed, ordinary HUD, replaced and unreadable menu registrations.");
}
