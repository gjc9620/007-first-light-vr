// SPDX-License-Identifier: GPL-3.0-or-later
#include "../integrations/scene-camera/theatre_idle.hpp"
#include "../integrations/native-stereo/scene_activity.hpp"
#include "theatre_discovery.hpp"
#include <iostream>
#include <stdexcept>

namespace {
using namespace flvr::preview;
unsigned checks{};
void require(bool ok,const char* message){
    if(!ok)throw std::runtime_error(message);
    ++checks;
}
MenuSample advancing(uint64_t step){
    const auto e=1000+step;
    return {42,13,4,e,e-3,e,{e-1,e-1},{0x100,0x200}};
}
void boundaries(){
    TheatreIdle gate;
    unsigned calls{};
    auto tick=[&](uint64_t ms,MenuKind kind=MenuKind::loadout){
        return gate.update(kind,ms,[&]{++calls;return advancing(ms);});
    };
    for(unsigned i=0;i<500;++i)tick(i*10,MenuKind::none);
    require(!calls,"sampled gameplay");
    for(unsigned i=0;i<3250;++i)require(!tick(5000+i),"released too early");
    require(calls==12,"poll frequency");
    auto proof=tick(8250);
    require(proof&&proof->elapsedMs==3000&&proof->samples==13&&
            proof->lastEpoch-proof->firstEpoch==3000&&proof->lastShown-proof->firstShown==3000,"missing measured interval");
    for(unsigned i=1;i<=20;++i)require(!tick(8250+i*250),"second release");
    require(calls==13,"continued sampling after proof");
    gate.cancel();
    for(unsigned i=0;i<13;++i)require(!tick(i*250,MenuKind::pause),"short pause");
    require(tick(3250,MenuKind::pause).has_value(),"pause proof");
    gate.cancel();
    for(unsigned i=0;i<=12;++i)tick(i*250);
    require(!tick(3250,MenuKind::pause),"changed menu reason");
    for(unsigned i=1;i<=12;++i)tick(3250+i*250,MenuKind::pause);
    require(!tick(7000,MenuKind::pause),"gap in updates");
    require(!tick(100,MenuKind::pause),"clock reversal");
    flvr::SceneActivity activity;
    require(!activity.gameplay(true,true,false)&&!activity.paused_only(),"zero delta alone counted as pause");
    activity.notify("Paused");require(activity.paused_only(),"missing pause");
    activity.notify("IntroCutStart");require(!activity.paused_only(),"cinematic overlaps pause");
    activity.notify("IntroCutEnd");require(activity.paused_only(),"lost pause after cutscene");
    activity.notify("GameplayStop");require(!activity.paused_only(),"stopped scene");
    activity.notify("Resumed");require(!activity.gameplay(true,true,true),"stopped game restarted");
    activity.notify("GameplayStart");require(activity.gameplay(true,true,true),"game did not resume");
}
template<class Change>void reject(Change change,const char* what){
    TheatreIdle idle;
    auto tick=[&](unsigned i,bool invalid){
        return idle.update(MenuKind::loadout,i*250,[&]{
            auto sample=advancing(i);
            if(invalid)change(sample);
            return sample;
        });
    };
    for(unsigned i=0;i<=12;++i)tick(i,false);
    require(!tick(13,true),what);
    for(unsigned i=14;i<=24;++i)require(!tick(i,false),what);
    bool recovered=false;
    for(unsigned i=25;i<=28;++i)recovered|=bool(tick(i,false));
    require(recovered,"no recovery after verified replacement");
}
void receipts(){
    // Private, process-scoped page only. No desktop, device, game, or runtime.
    using namespace flvr::theatre;
    Discovery producer(GetCurrentProcessId()),viewer(GetCurrentProcessId());
    require(!producer.receipt().serial,"missing viewer");
    auto id=viewer.request();const auto first=new_endpoint();
    producer.publish(id,first);
    require(!producer.receipt().serial,"published before shown");
    viewer.shown(id,61,first.generation);
    auto r=producer.receipt();
    require(r.request==id&&r.serial==61&&r.version,"valid acknowledgement");
    auto replacement=new_endpoint();
    producer.publish(id,replacement);
    require(!producer.receipt().serial,"retired image retained");
    viewer.shown(id,64,first.generation);
    require(!producer.receipt().serial,"retired viewer accepted");
    viewer.shown(id,65,replacement.generation);
    require(producer.receipt().serial==65&&producer.receipt().version!=r.version,"new generation");
    viewer.shown(id,0);require(!producer.receipt().serial,"hidden");
    viewer.shown(id,67,replacement.generation);
    producer.withdraw();require(!producer.receipt().serial,"withdrawn");
    producer.publish(id,replacement);viewer.shown(id,68,replacement.generation);
    viewer.cancel(id);require(!producer.receipt().serial,"cancelled");
}
}
int main()try{
    boundaries();
    reject([](auto& s){s.shown=0;},"no acknowledgement");
    reject([](auto& s){s.shown=s.present+1;},"future menu");
    reject([](auto& s){s.shown=s.present-13;},"stale menu");
    reject([](auto& s){--s.shown;},"frozen menu");
    reject([](auto& s){s.rig++;},"rebuilt rig");
    reject([](auto& s){s.request++;},"companion restarted");
    reject([](auto& s){s.output+=2;},"resized output");
    reject([](auto& s){s.owners[0]=0;},"missing left");
    reject([](auto& s){s.owners[1]=s.owners[0];},"aliased eyes");
    reject([](auto& s){++s.owners[0];},"replaced eye");
    reject([](auto& s){++s.rendered[0];},"mismatched epoch");
    reject([](auto& s){s.rendered={0,0};},"missing epochs");
    reject([](auto& s){s.renderer+=10;},"old eye stamps");
    reject([](auto& s){--s.renderer;--s.rendered[0];--s.rendered[1];},"stalled rendering");
    reject([](auto& s){--s.present;},"no new primary");
    receipts();
    std::cout<<checks<<" assertions passed, including 15 broken sequences and native theatre receipt lifecycle.\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
