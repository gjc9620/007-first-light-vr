// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace flvr {
struct CursorRegion {
    int64_t left{},top{},right{},bottom{};
    bool contains(const CursorRegion& desktop) const noexcept {
        return desktop.left<desktop.right&&desktop.top<desktop.bottom&&
               left<=desktop.left&&top<=desktop.top&&right>=desktop.right&&bottom>=desktop.bottom;
    }
};

// A positive decision is short-lived. Recheck ownership immediately before
// changing window geometry. No branch can request a change to the cursor clip.
struct DesktopState {
    bool exactForeground{},onInputDesktop{},captured{};
    CursorRegion clip{},desktop{};
    bool canShrink() const noexcept {
        return exactForeground&&onInputDesktop&&!captured&&clip.contains(desktop);
    }
};
class ForegroundHotkey {
    bool down{};
public:
    bool pressed(bool now,bool foreground) noexcept {
        const bool edge=now&&!down;
        down=now; // Returning to the game with a held key is not a new press.
        return edge&&foreground;
    }
};
} // namespace flvr
