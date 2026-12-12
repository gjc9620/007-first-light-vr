// SPDX-License-Identifier: GPL-3.0-or-later
#include "theatre_discovery.hpp"
#include <array>
#include <cstring>
#include <format>
#include <stdexcept>
#include <objbase.h>

namespace flvr::theatre {
namespace {
struct Page {
    alignas(8) volatile LONG64 request,version,ready,guidLo,guidHi,visibleRequest,visibleSerial,heartbeat,window,visibleVersion;
};
LONG64 read(volatile LONG64* word){return InterlockedCompareExchange64(word,0,0);}
}
struct Discovery::Data {
    DWORD pid;
    HANDLE mapping{};
    Page* page{};
    ~Data(){if(page)UnmapViewOfFile(page);if(mapping)CloseHandle(mapping);}
};
Discovery::Discovery(DWORD pid):data(std::make_unique<Data>()){
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    FILETIME birth{},exit{},kernel{},user{};
    if(!process)throw std::runtime_error("Missing theatre producer process");
    const BOOL ok=GetProcessTimes(process,&birth,&exit,&kernel,&user);
    CloseHandle(process);
    if(!ok)throw std::runtime_error("Missing producer creation time");
    auto channel=std::format(L"Local\\FirstLightVR.NativeTheatre.v2.{}.{:08x}{:08x}",pid,birth.dwHighDateTime,birth.dwLowDateTime);
    data->pid=pid;
    data->mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Page),channel.c_str());
    if(!data->mapping)throw std::runtime_error("Cannot open theatre rendezvous");
    data->page=static_cast<Page*>(MapViewOfFile(data->mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(Page)));
    if(!data->page)throw std::runtime_error("Cannot map theatre rendezvous");
}
Discovery::~Discovery()=default;
uint64_t Discovery::request(){
    GUID nonce{};if(FAILED(CoCreateGuid(&nonce)))throw std::runtime_error("Cannot obtain theatre request ID");
    LONG64 id{};std::memcpy(&id,nonce.Data4,sizeof(id));
    // A GUID's fourth group contains mandatory variant bits and is nonzero.
    InterlockedExchange64(&data->page->heartbeat,static_cast<LONG64>(GetTickCount64()));
    InterlockedExchange64(&data->page->request,id);
    return static_cast<uint64_t>(id);
}
void Discovery::cancel(uint64_t id){InterlockedCompareExchange64(&data->page->request,0,static_cast<LONG64>(id));}
void Discovery::heartbeat(uint64_t id){
    if(id && static_cast<uint64_t>(read(&data->page->request))==id)
        InterlockedExchange64(&data->page->heartbeat,static_cast<LONG64>(GetTickCount64()));
}
uint64_t Discovery::demand()const{
    const auto id=static_cast<uint64_t>(read(&data->page->request));
    const auto last=static_cast<uint64_t>(read(&data->page->heartbeat));
    return last && GetTickCount64()-last<2000?id:0;
}
void Discovery::publish(uint64_t request,const Endpoint& ep,HWND window){
    GUID guid{};if(!request||ep.producerPid!=data->pid||FAILED(CLSIDFromString(ep.generation.c_str(),&guid)))
        throw std::runtime_error("Invalid theatre announcement");
    std::array<LONG64,2> words{};std::memcpy(words.data(),&guid,sizeof(guid));
    auto* p=data->page;
    // A host process can reload after a partial announcement. Start at an odd
    // version even if the previous writer stopped while it was publishing.
    const LONG64 writing=read(&p->version)|1;
    InterlockedExchange64(&p->version,writing);
    InterlockedExchange64(&p->guidLo,words[0]);InterlockedExchange64(&p->guidHi,words[1]);
    InterlockedExchange64(&p->window,reinterpret_cast<LONG_PTR>(window));
    InterlockedExchange64(&p->ready,static_cast<LONG64>(request));InterlockedExchange64(&p->version,writing+1);
}
void Discovery::withdraw(){InterlockedExchange64(&data->page->ready,0);}
HWND Discovery::source_window(uint64_t id)const{
    auto* p=data->page;const auto version=read(&p->version);
    if((version&1)||!id||static_cast<uint64_t>(read(&p->ready))!=id)return nullptr;
    const auto hwnd=reinterpret_cast<HWND>(read(&p->window));
    DWORD pid{};
    return hwnd && GetWindowThreadProcessId(hwnd,&pid) && pid==data->pid &&
        GetAncestor(hwnd,GA_ROOT)==hwnd && read(&p->version)==version && static_cast<uint64_t>(read(&p->ready))==id ? hwnd : nullptr;
}
void Discovery::shown(uint64_t id,uint64_t serial,std::wstring_view generation){
    const auto version=read(&data->page->version);
    if(serial){
        const auto ep=find(id);
        if(!ep||ep->generation!=generation||read(&data->page->version)!=version)return;
    }
    InterlockedExchange64(&data->page->visibleSerial,static_cast<LONG64>(serial));
    InterlockedExchange64(&data->page->visibleRequest,static_cast<LONG64>(id));
    InterlockedExchange64(&data->page->visibleVersion,version);
}
uint64_t Discovery::last_shown(uint64_t id)const{
    if(!id||static_cast<uint64_t>(read(&data->page->visibleRequest))!=id||
        read(&data->page->visibleVersion)!=read(&data->page->version))return 0;
    return static_cast<uint64_t>(read(&data->page->visibleSerial));
}
TheatreReceipt Discovery::receipt()const{
    auto* p=data->page;
    const auto version=read(&p->version);
    const auto id=demand();
    if(!id||!version||(version&1)||static_cast<uint64_t>(read(&p->ready))!=id)return {};
    const auto serial=last_shown(id);
    if(!serial||version!=read(&p->version)||static_cast<uint64_t>(read(&p->ready))!=id||demand()!=id)return {};
    return {id,static_cast<uint64_t>(version),serial};
}
std::optional<Endpoint> Discovery::find(uint64_t requested)const{
    auto* p=data->page;
    if(!requested||demand()!=requested)return {};
    const auto v=read(&p->version);
    if((v&1)||static_cast<uint64_t>(read(&p->ready))!=requested)return {};
    std::array<LONG64,2> words{read(&p->guidLo),read(&p->guidHi)};
    if(read(&p->version)!=v||static_cast<uint64_t>(read(&p->ready))!=requested)return {};
    GUID guid{};std::memcpy(&guid,words.data(),sizeof(guid));
    wchar_t name[40]{};if(!StringFromGUID2(guid,name,40))return {};
    return Endpoint{data->pid,name};
}
}
