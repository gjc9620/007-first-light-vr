// SPDX-License-Identifier: GPL-3.0-or-later
#include "scene_activity.hpp"
#include <iostream>
#include <stdexcept>

int main() try {
    flvr::SceneActivity scene;
    auto expect = [&](bool expected, const char* transition) {
        if (scene.gameplay(true, true) != expected) throw std::runtime_error(transition);
    };
    if (scene.gameplay(false,true) || scene.gameplay(true,false)) return 1;
    expect(true,"local player in a running mission");
    scene.notify("Paused"); expect(false,"paused");
    scene.notify("GameplayStop"); scene.notify("Resumed"); expect(false,"resumed outside gameplay");
    scene.notify("IntroCutStart"); scene.notify("GameplayStart"); expect(false,"mission started inside cutscene");
    scene.notify("IntroCutEnd"); expect(true,"cutscene ended");
    scene.notify("GameplayStop"); scene.notify("GameplayStop"); scene.notify("Other"); expect(false,"duplicate stop");
    scene.notify("GameplayStart"); expect(true,"new mission");
    std::cout << "Passed six native scene events and overlapping menu states.\n";
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
