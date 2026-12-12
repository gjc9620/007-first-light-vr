// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <string_view>

namespace flvr {
// A paused game can also be stopped or in a cutscene. Each corresponding
// end event clears only its own reason for displaying the theatre.
class SceneActivity {
    enum Block : unsigned { stopped = 1, paused = 2, cinematic = 4 };
    std::atomic<unsigned> blocks{};
public:
    void notify(std::string_view event) {
        if (event == "GameplayStop") blocks.fetch_or(stopped);
        else if (event == "GameplayStart") blocks.fetch_and(~stopped);
        else if (event == "Paused") blocks.fetch_or(paused);
        else if (event == "Resumed") blocks.fetch_and(~paused);
        else if (event == "IntroCutStart") blocks.fetch_or(cinematic);
        else if (event == "IntroCutEnd") blocks.fetch_and(~cinematic);
    }
    bool paused_only() const { return blocks.load()==paused; }
    bool gameplay(bool scenePlaying, bool localCharacter, bool advancing) const {
        return scenePlaying && localCharacter && advancing && blocks.load() == 0;
    }
};
}
