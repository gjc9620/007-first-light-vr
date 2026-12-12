// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <cstdint>
#include <tlhelp32.h>
#include <cwchar>
#include "foreground_policy.hpp"

namespace flvr {
// Only accept the exact window on the current input desktop. Recheck
// after querying the desktop because focus may change while doing so.
inline DWORD active_input_thread(HWND target){
    if(!target||GetForegroundWindow()!=target)return 0;
    DWORD thread=GetWindowThreadProcessId(target,nullptr);
    if(!thread)return 0;
    auto desktop=GetThreadDesktop(thread);
    HDESK input=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    if(!input)return 0;
    wchar_t a[256]{},b[256]{};DWORD size{};
    const bool same=desktop&&GetUserObjectInformationW(desktop,UOI_NAME,a,sizeof(a),&size)&&
                    GetUserObjectInformationW(input,UOI_NAME,b,sizeof(b),&size)&&a[0]&&!std::wcscmp(a,b);
    CloseDesktop(input);
    if(!same||GetForegroundWindow()!=target)return 0;
    return thread;
}

// The companion runs per-monitor DPI aware. Only resize a verified, decorated
// game window. The original top left and the two eye render targets stay put.
class CompactDesktop {
    struct Size {
        int width{}, height{};
        bool operator==(const Size&) const = default;
    };
    static constexpr Size compact{960,540};
    static bool permitted(HWND target,bool shrinking){
        const DWORD thread=active_input_thread(target);
        if(!thread)return false;
        // Restoring a size we already applied must remain possible when the
        // foreground game has captured the mouse in the smaller client.
        if(!shrinking)return true;
        GUITHREADINFO info{sizeof(info)};RECT clip{};
        if(!GetGUIThreadInfo(thread,&info)||!GetClipCursor(&clip))return false;
        const int64_t x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
        const DesktopState state{GetForegroundWindow()==target,true,info.hwndCapture!=nullptr,
            {clip.left,clip.top,clip.right,clip.bottom},
            {x,y,x+GetSystemMetrics(SM_CXVIRTUALSCREEN),y+GetSystemMetrics(SM_CYVIRTUALSCREEN)}};
        return state.canShrink();
    }
    using Guard=bool(*)(HWND,bool);
    using GamePresence=bool(*)();
    Guard guard;
    GamePresence gamePresent;
    DWORD owner;
    HANDLE process;
    HKEY settings{};
    Size saved{};
    Size readWindowSize() const {
        DWORD width{},height{},bytes=sizeof(DWORD);
        if(!settings ||
           RegGetValueW(settings,nullptr,L"WindowWidth",RRF_RT_REG_DWORD,nullptr,&width,&bytes)!=ERROR_SUCCESS ||
           RegGetValueW(settings,nullptr,L"WindowHeight",RRF_RT_REG_DWORD,nullptr,&height,&bytes)!=ERROR_SUCCESS)
            return {};
        return {int(width),int(height)};
    }
    static bool anotherGameRunning() {
        HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        if(snapshot==INVALID_HANDLE_VALUE)return true;
        PROCESSENTRY32W entry{sizeof(entry)};
        bool found=false;
        for(BOOL more=Process32FirstW(snapshot,&entry);more;more=Process32NextW(snapshot,&entry)) {
            if(!_wcsicmp(entry.szExeFile,L"007FirstLight.exe")){found=true;break;}
        }
        if(!found && GetLastError()!=ERROR_NO_MORE_FILES)found=true;
        CloseHandle(snapshot);
        return found;
    }
    void restoreAfterExit() {
        // This Retail build persists WM_SIZE immediately, even on a direct
        // exit from gameplay. Only revert a compact size we observed applying.
        if(!saved.width || readWindowSize()!=compact || gamePresent())return;
        const auto put=[&](const wchar_t* name,DWORD value) {
            return RegSetValueExW(settings,name,0,REG_DWORD,
                reinterpret_cast<const BYTE*>(&value),sizeof(value))==ERROR_SUCCESS;
        };
        if(put(L"WindowWidth",saved.width) && !put(L"WindowHeight",saved.height))
            put(L"WindowWidth",compact.width);
    }
    HWND window{};
    Size original{}, frame{};
    bool active{}, awaitingResize{}, disabled{};
    uint64_t changedAt{}, requestedAt{}, lastRestore{};
    bool measure(HWND target, Size& client, Size& borders) const {
        DWORD pid{};
        if(!target || !GetWindowThreadProcessId(target,&pid) || pid!=owner ||
           GetAncestor(target,GA_ROOT)!=target || GetWindow(target,GW_OWNER) ||
           IsZoomed(target) || IsIconic(target)) return false;
        const auto flags=GetWindowLongPtrW(target,GWL_STYLE);
        constexpr auto decorated=WS_THICKFRAME|WS_CAPTION;
        if((flags & decorated)!=decorated || (flags & WS_POPUP))return false;
        RECT inner{},outer{};
        if(!GetClientRect(target,&inner) || !GetWindowRect(target,&outer))return false;
        client={int(inner.right),int(inner.bottom)};
        borders={int(outer.right-outer.left-inner.right),int(outer.bottom-outer.top-inner.bottom)};
        return borders.width>=0 && borders.height>=0 && borders.width<=160 && borders.height<=200;
    }
    bool request(Size desired) const {
        if(!guard(window,desired==compact))return false;
        return SetWindowPos(window,nullptr,0,0,desired.width+frame.width,desired.height+frame.height,
            SWP_ASYNCWINDOWPOS|SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_NOMOVE)!=FALSE;
    }
    void restore(uint64_t now) {
        Size size,borders;
        if(measure(window,size,borders) && borders==frame &&
           (size==compact || (awaitingResize && size==original))) {
            if(!request(original))disabled=true;
        } else disabled=true;
        window=nullptr;
        awaitingResize=false;
        lastRestore=now;
    }
public:
    CompactDesktop(DWORD pid,HANDLE game,const wchar_t* subkey,Guard check=permitted,
                   GamePresence presence=anotherGameRunning)
        :guard(check),gamePresent(presence),owner(pid),process(game) {
        if(RegOpenKeyExW(HKEY_CURRENT_USER,subkey,0,KEY_QUERY_VALUE|KEY_SET_VALUE,&settings)!=ERROR_SUCCESS)
            disabled=true;
    }
    CompactDesktop(const CompactDesktop&)=delete;
    CompactDesktop& operator=(const CompactDesktop&)=delete;
    ~CompactDesktop(){
        if(WaitForSingleObject(process,0)==WAIT_OBJECT_0)restoreAfterExit();
        else if(window)restore(GetTickCount64());
        if(settings)RegCloseKey(settings);
    }

    void update(HWND target,bool stereo,uint64_t now) {
        if(disabled)return;
        if(active!=stereo){active=stereo;changedAt=now;}
        if(window) {
            if(target && window!=target){restore(now);disabled=true;return;}
            // A swapchain resize itself can interrupt stereo for several hundred
            // milliseconds. Let the game finish before interpreting the signal.
            if(!stereo && now-changedAt>=150 && now-requestedAt>=2000) {
                if(!guard(window,false))return; // Revisit after the player returns.
                if(changedAt-requestedAt<1500)disabled=true;
                restore(now);
                return;
            }

            Size size,borders;
            if(!measure(window,size,borders))return;
            if(size==compact && borders==frame) {
                if(awaitingResize)saved=original;
                awaitingResize=false;
                return;
            }
            // A user resize or a clamp by the game takes priority.
            if(!awaitingResize || size!=original || now-requestedAt>=2000) {
                saved={};
                if(size==original)restore(now);
                window=nullptr;
                disabled=true;
            }
            return;
        }
        if(saved.width && readWindowSize()!=compact)saved={};
        if(!stereo || now-changedAt<1500 || (lastRestore && now-lastRestore<4000))return;
        if(!guard(target,true)){changedAt=now;return;}
        if(!measure(target,original,frame))return;
        if(original.width<1280 || original.height<720 ||
           int64_t(original.width)*9!=int64_t(original.height)*16) return;
        if(readWindowSize()!=original)return;
        window=target;
        requestedAt=now;
        awaitingResize=request(compact);
        if(!awaitingResize){window=nullptr;disabled=true;}
    }
};
}
