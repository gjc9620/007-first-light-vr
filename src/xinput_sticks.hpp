// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "recenter.hpp"
#include <windows.h>
#include <Xinput.h>

namespace flvr {
inline std::optional<StickButtons> xinput_sticks(unsigned slot) noexcept {
    XINPUT_STATE state{};
    if(XInputGetState(slot,&state)!=ERROR_SUCCESS)return {};
    const auto buttons=state.Gamepad.wButtons;
    return StickButtons{(buttons&XINPUT_GAMEPAD_LEFT_THUMB)!=0,
                        (buttons&XINPUT_GAMEPAD_RIGHT_THUMB)!=0};
}
} // namespace flvr
