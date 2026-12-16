// SPDX-License-Identifier: GPL-3.0-or-later
#include "recenter.hpp"
#include "foreground_policy.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
unsigned checks{};
void expect(bool v,const char* message){
    if(!v)throw std::runtime_error(message);
    ++checks;
}
struct Sim {
    flvr::RecenterButtons pad;
    unsigned reads{};
    // 1 = L3, 2 = R3, 3 = both, 0 = released, -1 = disconnected.
    bool tick(uint64_t t,int a,int b=0,bool focused=true){
        const std::array<int,4> states{a,b,-1,-1};
        return pad.poll(focused,t,[&](unsigned i)->std::optional<flvr::StickButtons>{
            ++reads;
            if(states[i]<0)return {};
            return flvr::StickButtons{(states[i]&1)!=0,(states[i]&2)!=0};
        });
    }
};
}
int main()try {
    {
        Sim s;
        expect(!s.tick(0,0)&&s.tick(10,3),"simultaneous L3 + R3");
        expect(!s.tick(20,3)&&!s.tick(500,3),"held chord repeated");
        expect(!s.tick(520,2)&&!s.tick(550,3),"partial release repeated");
        expect(!s.tick(600,0)&&!s.tick(650,1)&&s.tick(680,3),"left then right");
        expect(!s.tick(710,0)&&!s.tick(740,2)&&s.tick(770,3),"right then left");
        expect(!s.tick(800,0)&&!s.tick(820,1),"chord leaked into double press");
        expect(!s.tick(850,0)&&s.tick(900,1)&&!s.tick(930,3),"double L3 then chord repeated");
    }
    {
        Sim s;
        expect(!s.tick(0,0)&&!s.tick(20,1,2)&&!s.tick(40,0,0),"cross-pad chord");
        expect(s.tick(60,0,3),"secondary controller chord");
        expect(!s.tick(80,3,3,false)&&!s.tick(100,3,3),"chord held on focus change");
        expect(!s.tick(120,0)&&s.tick(140,3),"new chord after focus");
        expect(!s.tick(170,-1)&&!s.tick(1200,3),"chord held on reconnect");
        expect(!s.tick(1250,0)&&s.tick(1310,3),"new chord after reconnect");
    }
    {
        flvr::PendingCenter pending;
        expect(!pending.update(false,true,false,0,[]{return true;}),"auto center reported as manual");
        expect(pending.update(true,true,true,10,[]{return true;}),"manual center missed");
        expect(!pending.update(true,true,true,100,[]{return false;}),"tracking loss reported success");
        expect(pending.update(true,true,false,200,[]{return true;}),"manual retry missed");
        expect(!pending.update(true,true,false,300,[]{return true;}),"manual retry repeated");
    }
    {
        Sim s;
        expect(!s.tick(0,0)&&s.pad.connected(),"initial release");
        expect(!s.tick(20,1)&&!s.tick(100,1)&&!s.tick(160,0),"one press or hold");
        expect(s.tick(220,1),"double L3");
        expect(!s.tick(240,1)&&!s.tick(280,0)&&!s.tick(330,1),"third tap retriggered");
        expect(!s.tick(370,0)&&s.tick(440,1),"second independent double press");
    }
    {
        Sim s;
        flvr::ForegroundHotkey key;
        flvr::PendingCenter pending;
        unsigned keyReads=0,placements=0,queries=0;
        auto frame=[&](uint64_t t,bool pressed,bool visible,bool changed=false){
            bool focus=flvr::recenter_focus(true,changed,[&]{++queries;return visible;});
            bool k=key.poll(focus,[&]{++keyReads;return pressed;});
            bool c=s.tick(t,pressed,0,focus);
            return std::pair{k,c};
        };
        const std::pair neither{false,false};
        frame(0,false,false);
        frame(30,true,false);
        frame(60,false,false);
        pending.update(true,true,true,60,[&]{++placements;return false;});
        const unsigned reads=s.reads;
        expect(frame(80,true,true)==neither&&s.reads==reads&&keyReads==3,"dashboard input leaked");
        pending.update(true,false,false,80,[&]{++placements;return true;});
        expect(frame(120,true,false,true)==neither&&frame(150,true,false)==neither,"button held after dashboard");
        pending.update(true,true,false,150,[&]{++placements;return true;});
        expect(placements==1,"tracking retry survived dashboard");
        frame(170,false,false);
        expect(frame(200,true,false)==std::pair{true,false},"stale pre-dashboard tap");
        frame(220,false,false);
        expect(frame(250,true,false)==std::pair{true,true},"fresh double click after dashboard");
        frame(270,false,false);frame(300,true,false);frame(320,false,false);
        // Both transitions happened between polls. The final visibility is false.
        const unsigned before=queries;
        expect(frame(340,false,false,true)==neither&&queries==before,"missed dashboard transition");
        frame(360,false,false);
        expect(!frame(380,true,false).second,"tap spanned brief dashboard");
        expect(!flvr::recenter_focus(false,false,[]()->bool{throw std::runtime_error("background query");}),
               "inactive desktop accepted");
    }
    for(auto gap:{449u,450u,451u,900u}){
        Sim s;s.tick(0,0);s.tick(50,1);s.tick(140,0);
        expect(s.tick(50+gap,1)==(gap<=450),"double-press timing boundary");
    }
    {
        Sim s;s.tick(0,0);s.tick(50,1);s.tick(100,0);
        expect(!s.tick(150,0,1),"did not isolate controller slots");
        s.tick(190,0,0);
        expect(s.tick(250,0,1),"secondary pad double press");
    }
    {
        Sim s;s.tick(0,0);s.tick(70,1);s.tick(120,0);
        const auto reads=s.reads;
        expect(!s.tick(150,1,0,false)&&s.reads==reads&&!s.pad.connected(),"background input queried");
        expect(!s.tick(200,1)&&!s.tick(240,0)&&!s.tick(300,1),"focus change preserved an old press");
        expect(!s.tick(320,0)&&s.tick(400,1),"new double press after focus");
    }
    {
        Sim s;s.tick(0,0);s.tick(20,1);s.tick(50,-1);
        expect(!s.tick(150,1)&&!s.tick(1060,1),"connect while held");
        s.tick(1110,0);expect(!s.tick(1200,1),"stale edge after disconnect");
        s.tick(1230,0);expect(s.tick(1320,1),"hot-plug recovery");
        expect(!s.tick(800,0),"time reversal");
    }
    {
        flvr::ForegroundHotkey key;
        auto held=[] {return true;};
        expect(!key.poll(true,held)&&!key.poll(true,[]{return false;}),"held F8 at startup");
        expect(key.poll(true,held)&&!key.poll(true,held),"F8 compatibility");
        flvr::PendingCenter pending;
        unsigned tries=0;
        bool valid=false;
        auto place=[&]{++tries;return valid;};
        pending.update(true,true,true,30,place);
        valid=true;
        pending.update(true,true,false,160,place);
        pending.update(true,true,false,220,place);
        expect(tries==2,"one tracking recovery and one success");
        valid=false;pending.update(true,true,true,400,place);
        pending.update(true,true,false,1901,place);
        expect(tries==3,"tracking timeout");
        pending.update(true,true,true,2200,place);
        pending.update(true,false,false,2250,place);
        pending.update(true,true,false,2300,place);
        expect(tries==4,"pending action survived focus loss");
    }
    {
        auto forward=flvr::upright_screen(0,1,0,1.7f,0);
        expect(forward&&forward->tx==0&&forward->ty==1.7f&&forward->tz==-2.4f,"straight ahead");
        auto yaw=flvr::upright_screen(.8f,0,3,1.5f,4);
        expect(yaw&&std::abs(yaw->tx-.6f)<1.e-6f&&yaw->ty==1.5f&&yaw->tz==4,"turned head position");
        expect(!flvr::upright_screen(0,0,0,1,1)&&!flvr::upright_screen(NAN,1,0,1,1),"degenerate orientation");
    }
    std::cout<<checks<<" recenter checks passed with simulated button states and poses.\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
