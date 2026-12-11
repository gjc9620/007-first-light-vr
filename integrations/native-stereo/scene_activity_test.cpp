// SPDX-License-Identifier: GPL-3.0-or-later
#include "scene_activity.hpp"
#include "completed_slot.hpp"
#include "eye_slots.hpp"
#include <iostream>
#include <stdexcept>

int main() try {
    int left{}, right{}, incoming{};
    alignas(16) flvr::EyeSlots nodes{};
    const flvr::EyeSlots pair{&left,&right};
    using Action = flvr::GraphRegistration;
    if (flvr::graph_registration(pair,{},false) != Action::Wait ||
        flvr::graph_registration(pair,{&left,nullptr},false) != Action::Wait ||
        flvr::graph_registration(pair,{&left,&incoming},false) != Action::Wait ||
        flvr::graph_registration(pair,{&right,&left},false) != Action::Wait ||
        flvr::graph_registration(pair,pair,false) != Action::Reuse ||
        flvr::graph_registration(pair,{},true) != Action::Populate ||
        flvr::graph_registration(pair,{nullptr,&right},true) != Action::Wait ||
        flvr::graph_registration(pair,pair,true) != Action::Reuse) return 1;
    if (flvr::publish_empty_nodes(nodes.data(),{&left,&left}) ||
        !flvr::publish_empty_nodes(nodes.data(),pair) || nodes != pair ||
        flvr::publish_empty_nodes(nodes.data(),{&incoming,&right}) || nodes != pair)
        return 1;
    nodes = {nullptr,&incoming};
    if (flvr::publish_empty_nodes(nodes.data(),pair) || nodes != flvr::EyeSlots{nullptr,&incoming})
        return 1;
    if (!flvr::no_eyes({}) || flvr::no_eyes({&left,nullptr}) ||
        flvr::both_eyes({&left,nullptr}) || flvr::both_eyes({&left,&left}) ||
        !flvr::both_eyes({&left,&right}) ||
        flvr::displaced_eye(&left,&incoming,nullptr) != &incoming ||
        flvr::displaced_eye(&left,&incoming,&right) ||
        flvr::displaced_eye(&left,&left,nullptr) ||
        flvr::displaced_eye(&left,nullptr,nullptr)) return 1;
    flvr::CompletedSlot slots;
    for (int initial : {0,1}) {
        if (!slots.arm(initial) || slots.observe(initial) || slots.observe(9)) return 1;
        // The game's queued cleanup may run before either SDK Present callback.
        if (slots.observe(1-initial) != initial || slots.observe(1-initial) ||
            slots.observe(initial) != 1-initial) return 1;
    }
    flvr::SceneActivity scene;
    auto expect = [&](bool expected, const char* transition) {
        if (scene.gameplay(true, true, true) != expected) throw std::runtime_error(transition);
    };
    if (scene.gameplay(false,true,true) || scene.gameplay(true,false,true) ||
        scene.gameplay(true,true,false)) return 1;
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
