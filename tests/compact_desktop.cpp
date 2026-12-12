// SPDX-License-Identifier: GPL-3.0-or-later
#include "compact_desktop.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
bool foreground=true,freePointer=true,anotherInstance=false;
bool simulateGamePresence(){return anotherInstance;}
bool simulateForeground(HWND target,bool shrink){return target&&foreground&&(!shrink||freePointer);}
struct Settings {
    std::wstring path=L"Software\\FirstLightVRSizingTest-"+std::to_wstring(GetCurrentProcessId());
    HANDLE done=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HKEY key{};
    Settings() {
        DWORD disposition{};
        require(done && RegCreateKeyExW(HKEY_CURRENT_USER,path.c_str(),0,nullptr,REG_OPTION_VOLATILE,
            KEY_QUERY_VALUE|KEY_SET_VALUE,nullptr,&key,&disposition)==ERROR_SUCCESS &&
            disposition==REG_CREATED_NEW_KEY,"create isolated volatile settings");
        set(1920,1080);
    }
    void set(DWORD w,DWORD h) {
        require(RegSetValueExW(key,L"WindowWidth",0,REG_DWORD,reinterpret_cast<const BYTE*>(&w),sizeof(w))==ERROR_SUCCESS &&
                RegSetValueExW(key,L"WindowHeight",0,REG_DWORD,reinterpret_cast<const BYTE*>(&h),sizeof(h))==ERROR_SUCCESS,
                "write fixture size");
    }
    void expect(DWORD w,DWORD h) {
        DWORD v{},bytes=sizeof(v);
        require(RegGetValueW(key,nullptr,L"WindowWidth",RRF_RT_REG_DWORD,nullptr,&v,&bytes)==ERROR_SUCCESS && v==w &&
                RegGetValueW(key,nullptr,L"WindowHeight",RRF_RT_REG_DWORD,nullptr,&v,&bytes)==ERROR_SUCCESS && v==h,
                "unexpected saved size");
    }
    ~Settings(){
        RegCloseKey(key);
        RegDeleteKeyW(HKEY_CURRENT_USER,path.c_str());
        CloseHandle(done);
    }
};
struct TestWindow {
    HWND handle{};
    explicit TestWindow(DWORD style=WS_OVERLAPPEDWINDOW) {
        handle=CreateWindowExW(WS_EX_NOACTIVATE,L"STATIC",L"VR sizing test",style,
            0,0,800,600,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        require(handle!=nullptr,"create window");
        resize(1920,1080);
    }
    void resize(int width,int height) const {
        RECT c{},r{};
        require(GetWindowRect(handle,&r) && GetClientRect(handle,&c),"measure window");
        require(SetWindowPos(handle,nullptr,0,0,width+r.right-r.left-c.right,
            height+r.bottom-r.top-c.bottom,SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOMOVE),"test resize");
    }
    void expect(int width,int height) const {
        RECT c{};
        require(GetClientRect(handle,&c) && c.right==width && c.bottom==height,"unexpected client size");
    }
    ~TestWindow(){DestroyWindow(handle);}
};
}
int main()try {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Settings config;
    TestWindow game;
    const auto pid=GetCurrentProcessId();
    {
        flvr::CompactDesktop desktop(pid,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        foreground=false;
        desktop.update(game.handle,true,1);
        desktop.update(game.handle,true,1900);
        game.expect(1920,1080);
        foreground=true;freePointer=false;
        desktop.update(game.handle,true,3800);
        game.expect(1920,1080);
        freePointer=true;
        desktop.update(game.handle,true,5500);
        desktop.update(game.handle,true,5600);
        game.expect(960,540);
        foreground=false;
        desktop.update(game.handle,false,8000);
        desktop.update(game.handle,false,8250);
        game.expect(960,540);
        foreground=true;
        desktop.update(game.handle,false,8400);
        game.expect(1920,1080);
    }
    {
        flvr::CompactDesktop desktop(pid,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        desktop.update(game.handle,true,1);
        desktop.update(game.handle,true,1499);
        game.expect(1920,1080);
        desktop.update(game.handle,true,1501);
        desktop.update(game.handle,true,1520);
        game.expect(960,540);
        desktop.update(game.handle,false,1550);
        desktop.update(game.handle,true,1650);
        game.expect(960,540);
        desktop.update(game.handle,false,2000);
        desktop.update(game.handle,false,2600);
        game.expect(960,540);
        desktop.update(game.handle,true,2750);
        desktop.update(game.handle,false,4100);
        desktop.update(game.handle,false,4260);
        game.expect(1920,1080);
        desktop.update(game.handle,true,4300);
        desktop.update(game.handle,true,6000);
        game.expect(1920,1080);
        desktop.update(game.handle,true,8500);
        game.expect(960,540);
    }
    game.expect(1920,1080);
    {
        flvr::CompactDesktop desktop(pid,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        desktop.update(game.handle,true,1);
        desktop.update(game.handle,true,1700);
        desktop.update(game.handle,true,1800);
        game.resize(1600,900);
        desktop.update(game.handle,false,4000);
        desktop.update(game.handle,false,4300);
        desktop.update(game.handle,true,4400);
        desktop.update(game.handle,true,9200);
        game.expect(1600,900);
    }
    {
        flvr::CompactDesktop interrupted(pid,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        config.set(1600,900);
        interrupted.update(game.handle,true,1);
        interrupted.update(game.handle,true,1700);
        interrupted.update(game.handle,false,2000);
        interrupted.update(game.handle,false,4000);
        interrupted.update(game.handle,true,4100);
        interrupted.update(game.handle,true,9000);
        game.expect(1600,900);
    }
    {
        TestWindow borderless(WS_POPUP);
        flvr::CompactDesktop desktop(pid,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        desktop.update(borderless.handle,true,1);
        desktop.update(borderless.handle,true,2000);
        borderless.expect(1920,1080);
        game.resize(1600,1000);
        desktop.update(game.handle,true,4100);
        game.expect(1600,1000);
    }
    {
        flvr::CompactDesktop wrong(pid+1,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        config.set(1280,720);
        game.resize(1280,720);
        wrong.update(game.handle,true,1);
        wrong.update(game.handle,true,9000);
        game.expect(1280,720);
    }
    {
        flvr::CompactDesktop desktop(pid,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        desktop.update(game.handle,true,1);
        desktop.update(game.handle,true,1700);
        game.expect(960,540);
        config.set(960,540);
        desktop.update(game.handle,true,2000);
        SetEvent(config.done);
    }
    config.expect(1280,720);
    ResetEvent(config.done);
    {
        game.resize(1280,720);
        flvr::CompactDesktop desktop(pid,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        desktop.update(game.handle,true,1);
        desktop.update(game.handle,true,1700);
        desktop.update(game.handle,true,1800);
        config.set(1600,900);
        SetEvent(config.done);
    }
    config.expect(1600,900);
    ResetEvent(config.done);
    {
        game.resize(1920,1080);
        config.set(1920,1080);
        flvr::CompactDesktop desktop(pid,config.done,config.path.c_str(),simulateForeground,simulateGamePresence);
        desktop.update(game.handle,true,1);
        desktop.update(game.handle,true,1700);
        game.expect(960,540);
        config.set(960,540);
        desktop.update(game.handle,true,2000);
        anotherInstance=true;
        SetEvent(config.done);
    }
    config.expect(960,540);
    std::cout<<"Compact desktop window lifecycle passed.\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
