// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "blit.hpp"
#include <dxgi1_2.h>
#include <algorithm>
#include <cstdint>

namespace flvr::oxr {

inline CursorOverlay map_cursor(POINT point, LONG cw, LONG ch, UINT w, UINT h,
                                DXGI_SCALING scaling=DXGI_SCALING_STRETCH) noexcept {
    if(!w||!h||cw<=0||ch<=0||point.x<0||point.x>=cw||point.y<0||point.y>=ch)return {};
    // Compute the image's destination rectangle within the client. Black
    // bars already present in the back buffer are part of the source.
    float width=float(cw),height=float(ch),left=0,top=0;
    if(scaling==DXGI_SCALING_ASPECT_RATIO_STRETCH){
        const float scale=(std::min)(width/w,height/h);
        width=w*scale;height=h*scale;
        left=(cw-width)*.5f;top=(ch-height)*.5f;
    }else if(scaling==DXGI_SCALING_NONE){
        width=float(w);height=float(h);
    }
    const float u=(point.x+.5f-left)/width,v=(point.y+.5f-top)/height;
    if(u<0||v<0||u>=1||v>=1)return {};
    return {u,v,1080.f*w/h,1080.f};
}

struct CursorActivity {
    POINT last{};
    uint64_t sampled{},hideAfter{};
    bool active{};
    bool visible(POINT p,bool systemVisible,bool clicked,uint64_t now) noexcept {
        // Ignore a parked hidden cursor on returning from gameplay or a
        // gamepad-only menu. Real movement works even after ShowCursor(FALSE).
        const bool fresh=!active||now<sampled||now-sampled>1000;
        if(fresh)hideAfter=0;
        if(clicked||(!fresh&&(p.x!=last.x||p.y!=last.y)))hideAfter=now+5000;
        last=p;sampled=now;active=true;
        return systemVisible||now<hideAfter;
    }
};

class MenuCursor {
    CursorActivity activity;
    HWND previous{};
    static bool simulated() noexcept {
        // A process-local, deterministic fixture for the isolated XR mock.
        // Never change the OS cursor, input state, window or clip region.
        wchar_t flag[2]{};
        return GetEnvironmentVariableW(L"FLVR_QA_MENU_CURSOR",flag,2)==1&&flag[0]==L'1'&&
               GetEnvironmentVariableW(L"XR_RUNTIME_JSON",nullptr,0)&&
               GetEnvironmentVariableW(L"FLVR_MOCK_LOG",nullptr,0);
    }
    const bool fixture=simulated();
public:
    CursorOverlay sample(HWND hwnd,UINT w,UINT h,DXGI_SCALING scaling=DXGI_SCALING_STRETCH) noexcept {
        if(!w||!h)return {};
        if(fixture)return {.625f,.375f,1080.f*w/h,1080.f};
        HWND fg=GetForegroundWindow();
        if(!hwnd)hwnd=fg;
        DWORD pid{};
        if(hwnd!=previous)activity={};
        previous=hwnd;
        if(!hwnd||fg!=hwnd||!GetWindowThreadProcessId(hwnd,&pid)||
           pid!=GetCurrentProcessId()||IsIconic(hwnd)||!IsWindowVisible(hwnd)){
            activity={};return {};
        }
        // Resolve cursor, origin and client extent in the same physical
        // coordinate system, including on mixed-DPI multimonitor desktops.
        const auto old=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        POINT pt{};RECT rect{};
        const bool ok=GetCursorPos(&pt)&&ScreenToClient(hwnd,&pt)&&GetClientRect(hwnd,&rect);
        if(old)SetThreadDpiAwarenessContext(old);
        if(!ok){activity={};return {};}
        auto pointer=map_cursor(pt,rect.right,rect.bottom,w,h,scaling);
        if(!pointer.scaleY){activity={};return {};}
        CURSORINFO ci{sizeof(CURSORINFO)};
        const bool visible=GetCursorInfo(&ci)&&(ci.flags&CURSOR_SHOWING)!=0;
        const bool clicked=((GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000)!=0;
        return activity.visible(pt,visible,clicked,GetTickCount64())?pointer:CursorOverlay{};
    }
};

} // namespace flvr::oxr
