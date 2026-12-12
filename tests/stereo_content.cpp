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
