// SPDX-License-Identifier: GPL-3.0-or-later
#include "letterbox_policy.hpp"
#include <iostream>
#include <stdexcept>
using namespace flvr::letterbox;
namespace {
void expect(bool condition,const char* reason) {
    if(!condition)throw std::runtime_error(reason);
}
void openxrStartup() {
    Grid full{},dark{},wide{};
    for(auto& row:full)row.fill(70);
    for(unsigned r=4;r<8;++r)wide[r].fill(50);
    Detector d;
    auto sample=[&](unsigned gen,unsigned frame,unsigned ms,const Grid& picture) {
        d.advance(gen,ms);
        d.observe(gen,frame,ms,ms,1920,1080,picture);
    };
    // With no verified SDR surface (or the legacy runtime) preserve the
    // original detector. An optical change must start a fresh read sequence.
    d.advance(1,100);
    expect(!d.awaitingFull(),"Guard started for an unverified primary");
    d.advance(2,110,true,17);
    expect(d.awaitingFull()&&!d.changedOptics(17)&&d.changedOptics(18)&&!d.changedOptics(0),"First supported Present not protected");
    sample(2,1,150,full);sample(2,2,290,full);sample(2,3,410,full);
    expect(d.awaitingFull(),"Three observations before 300 ms released startup");
    sample(2,4,420,dark);sample(2,5,500,full);sample(2,6,650,full);
    d.observe(1,7,800,800,1920,1080,full);
    d.observe(2,6,800,800,1920,1080,full);
    expect(d.awaitingFull(),"Unknown, stale or duplicate observation bridged a full run");
    sample(2,7,800,full);
    expect(!d.awaitingFull(),"Three full observations spanning 300 ms did not release");
    d.advance(2,1200,true,17);sample(2,8,1250,dark);
    expect(!d.awaitingFull(),"Late unknown or repeated advance restarted a spent guard");
    sample(2,9,1300,wide);
    expect(!d.active()&&!d.awaitingFull(),"A single later wide vote restarted startup");
    sample(2,10,1450,wide);
    expect(d.active()&&!d.awaitingFull(),"Established later wide picture not recognized");

    d.advance(3,1500,true,18);
    expect(d.awaitingFull()&&!d.active(),"Generation inherited earlier wide evidence");
    d.observe(2,11,1600,1600,1920,1080,full);
    d.advance(3,3299);
    expect(d.awaitingFull(),"Missing samples timed out too early");
    d.advance(3,3300);
    expect(!d.awaitingFull()&&!d.active(),"No-sample startup was unbounded");
    sample(3,12,3450,wide);
    expect(!d.awaitingFull()&&!d.active(),"Late first sample rearmed the startup guard");
    d.advance(4,3500,true,18);  // A new swapchain with the same eye profile.
    for(unsigned i=0;i<13;++i)sample(4,20+i,3500+150*i,dark);
    expect(!d.awaitingFull()&&!d.active(),"Repeated dark samples extended the deadline");

    d.advance(5,5800,true,19);sample(5,40,5800,wide);sample(5,41,5950,wide);
    expect(d.active()&&d.awaitingFull(),"Wide handoff lost the display during startup");
    for(unsigned i=1;i<=12;++i)sample(5,41+i,5950+150*i,wide);
    expect(d.active()&&!d.awaitingFull(),"Startup timeout released established letterbox");
    for(unsigned i=1;i<=8;++i)sample(5,53+i,7750+150*i,full);
    expect(!d.active()&&!d.awaitingFull(),"Sustained gameplay failed to release established letterbox");
}
void exercise() {
    Grid wide{},full{},dark{};
    for(unsigned r=4;r<8;++r)wide[r].fill(50);
    for(auto& row:full)row.fill(70);
    expect(supported(1920,1080)&&supported(960,540)&&!supported(3440,1440)&&
           !supported(320,180)&&!supported(0,0),"Unexpected aspect ratio");
    expect(classify(wide)==Picture::wide && classify(full)==Picture::full &&
           classify(dark)==Picture::unknown,"Basic classification");
    for(unsigned r=0;r<12;++r) {
        auto bad=wide;
        if(r<4||r>=8) {
            for(unsigned x=0;x<4;++x)bad[r][x]=7;
            expect(classify(bad)==Picture::wide,"Minor noise lost");
            bad[r][4]=7;
            expect(classify(bad)!=Picture::wide,"Excessive noise accepted");
            bad=wide;bad[r][31]=15;
        } else bad[r].fill(5);
        expect(classify(bad)!=Picture::wide,"Missing edge accepted");
    }
    auto central=wide;
    for(unsigned y=4;y<8;++y)for(unsigned x=0;x<20;++x)central[y][x]=3;
    expect(classify(central)!=Picture::wide,"Central light mistaken for wide image");
    Detector detector;
    auto sample=[&](unsigned gen,unsigned frame,unsigned ms,const Grid& g,unsigned w=1920,unsigned h=1080) {
        detector.advance(gen,ms);
        detector.observe(gen,frame,ms,ms,w,h,g);
    };
    sample(1,1,100,wide);sample(1,1,251,wide);
    expect(!detector.active()&&detector.startingWide(251),"Startup confirmation");
    detector.observe(1,2,250,251,1920,1080,wide);
    expect(detector.active(),"Sustained bars did not route to theatre");
    sample(1,3,410,full);sample(1,4,560,dark);sample(1,5,710,full);
    expect(detector.active(),"Single frame released theatre");
    sample(1,6,860,full);
    expect(detector.active(),"Brief border changes exposed gameplay");
    sample(1,7,1010,wide);sample(2,8,1160,wide);
    detector.observe(1,9,1310,1310,1920,1080,wide);
    expect(!detector.active(),"Accepted stale scene evidence");
    sample(2,10,1460,wide,960,540);
    expect(!detector.active(),"Votes crossed resize");
    sample(2,11,1610,wide,960,540);
    expect(detector.active(),"Failed to resume after resize");
    detector.advance(2,2310);
    expect(!detector.active(),"Stale image kept theatre latched");
    detector.observe(2,12,1620,2310,960,540,wide);
    detector.observe(2,13,7000,2310,960,540,wide);
    sample(2,14,2400,wide,960,540);
    expect(!detector.active(),"Delayed or future capture counted");
    sample(2,15,2550,wide,960,540);
    for(unsigned i=1;i<=22;++i)sample(2,15+i,2550+150*i,dark,960,540);
    expect(detector.active(),"Premature release across a 3.3 second fade");
    for(unsigned i=23;i<=41;++i)sample(2,15+i,2550+150*i,dark,960,540);
    expect(!detector.active(),"Unknown samples held indefinitely");

    sample(3,60,9000,wide);sample(3,61,9150,wide);
    for(unsigned i=1;i<=7;++i)sample(3,61+i,9150+150*i,full);
    expect(detector.active(),"Premature release on a short full-frame transition");
    sample(3,69,10350,wide);
    sample(3,70,10500,wide);
    expect(detector.active(),"Stable wide frame lost");
    for(unsigned i=1;i<=8;++i)sample(3,70+i,10500+150*i,full);
    expect(!detector.active()&&!detector.startingWide(11700),"No return on sustained full-frame gameplay");
    sample(3,80,12000,wide);
    expect(!detector.startingWide(12000),"Later candidate treated as startup");
    sample(4,81,12500,wide);
    expect(!detector.startingWide(12900),"Provisional hold timed out");
    Routing state;
    expect(!state.change(0,1,10,true)&&!state.change(2,1,10,true)&&state.allows(10),"Manual or stale selection");
    expect(state.change(1,1,11,true)&&!state.allows(10)&&!state.allows(12),"In-flight eye accepted");
    expect(!state.change(1,1,10,false)&&state.change(1,1,15,false),"Out-of-order release");
    expect(!state.allows(14)&&!state.allows(15)&&state.allows(16),"Stale eye on release");
}
}
int main()try{
    openxrStartup();
    exercise();
    std::cout<<"Letterbox evidence, noise, fades, sessions, stale reads and handoff boundaries passed.\n";
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
