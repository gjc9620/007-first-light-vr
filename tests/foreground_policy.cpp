// SPDX-License-Identifier: GPL-3.0-or-later
#include "foreground_policy.hpp"
#include <stdexcept>
#include <iostream>

int main()try{
    auto expect=[](bool ok){if(!ok)throw std::runtime_error("Unexpected foreground decision");};
    constexpr flvr::CursorRegion monitors{-1920,-240,2560,1440};
    flvr::DesktopState state{true,true,false,monitors,monitors};
    expect(state.canShrink());
    state.exactForeground=false;expect(!state.canShrink());
    state.exactForeground=true;state.onInputDesktop=false;expect(!state.canShrink());
    state.onInputDesktop=true;state.captured=true;expect(!state.canShrink());
    state.captured=false;
    for(auto r:{flvr::CursorRegion{},flvr::CursorRegion{0,0,960,540},flvr::CursorRegion{0,0,2560,1440},
                flvr::CursorRegion{-1920,-240,2560,1439},flvr::CursorRegion{-1919,-240,2560,1440}}){
        state.clip=r;expect(!state.canShrink());
    }
    state.clip=monitors;state.desktop={};expect(!state.canShrink());
    flvr::ForegroundHotkey key;
    expect(!key.pressed(true,false));expect(!key.pressed(true,true));expect(!key.pressed(false,true));
    expect(key.pressed(true,true));expect(!key.pressed(true,true));expect(!key.pressed(false,false));
    expect(key.pressed(true,true));
    std::cout<<"Foreground focus, capture, clipped and multi-monitor bounds, held F8 passed.\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
