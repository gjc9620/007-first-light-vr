// SPDX-License-Identifier: GPL-3.0-or-later
#include "stereo_content.hpp"
#include <iostream>
#include <stdexcept>
using Grid=std::array<std::array<uint32_t,256>,2>;
void expect(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
int main() try {
    flvr::preview::StereoContent gate;
    Grid sky{}, sparse{}, room{};
    for(unsigned i=0;i<256;++i) {
        sky[0][i]=sky[1][i]=i+1;
        room[0][i]=i+1;room[1][i]=2*i+1;
        if(i<5)sparse[0][i]=i+1;
    }
    for(unsigned t=0;t<=800;t+=50)gate.observe(sky,t);
    expect(!gate.active()&&gate.differing==0,"identical sky must stay in theatre");
    for(unsigned t=850;t<=1500;t+=50)gate.observe(sparse,t);
    expect(!gate.active(),"isolated props on a flat buffer must stay in theatre");
    gate.observe(room,1550);gate.observe(room,1650);
    expect(!gate.active(),"brief evidence is insufficient");
    gate.observe(room,1700);
    expect(gate.active()&&gate.differing==255,"detailed eye pair must recover");
    for(unsigned t=1750;t<=2350;t+=50)gate.observe(sky,t);
    expect(gate.active(),"transient occlusion must not cause a switch");
    gate.observe(sky,2400);
    expect(!gate.active(),"sustained loss must restore theatre");
    for(unsigned t=2450;t<=2750;t+=50)gate.observe(room,t);
    expect(gate.active(),"scene must return after independent color resumes");
    const auto running=gate;
    auto fast=running;
    fast.observe(room,3350,{20,20,600,true});
    expect(fast.active(),"verified new pair lost a continuous scene");
    fast=running;
    fast.observe(room,3350,{20,19,600,true});
    expect(!fast.active(),"pre-stall full primary used to certify a new frame");
    auto cut=fast;
    cut.observe(room,3375,{21,20,25,false});
    cut.observe(room,3400,{22,21,25,true});
    expect(!cut.active(),"missed observation or camera cut kept fast resume armed");
    cut.observe(room,3500,{23,22,100,true});
    expect(cut.active(),"normal reacquisition lost after a cut");
    fast.observe(room,3375,{21,20,25,true});
    expect(fast.active(),"delayed matching primary failed to confirm continuity");
    for(auto proof:std::array<flvr::preview::Continuation,5>{{
        {20,21,600,true},{20,20,600,false},{20,20,20,true},{20,20,1001,true},{20,0,600,true}}}){
        auto safe=running;
        safe.observe(room,3350,proof);
        expect(!safe.active(),"future, skipped, backlogged, expired or absent evidence reopened projection");
    }
    auto dark=running;
    dark.observe(sky,3350,{20,20,600,true});
    dark.observe(room,3375,{21,21,25,true});
    expect(!dark.active(),"blank returning pair certified a scene");
    auto longPause=running;
    longPause.observe(room,3751,{20,20,999,true});
    expect(!longPause.active(),"overlong interruption retained projection");
    gate.observe(room,5400);
    expect(!gate.active(),"a missing observation window needs fresh evidence");
    Grid missing=room;missing[1].fill(0);
    for(unsigned t=5450;t<=6250;t+=50)gate.observe(missing,t);
    expect(!gate.active(),"a flat right eye must stay in theatre");
    Grid hallway{};
    for(unsigned i=0;i<16;++i){hallway[0][i]=i+1;hallway[1][i]=17-i;}
    for(unsigned t=6300;t<=6900;t+=50)gate.observe(hallway,t);
    expect(!gate.active(),"a thin line on a uniform background must stay in theatre");
    std::cout<<"Stereo content transitions passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
