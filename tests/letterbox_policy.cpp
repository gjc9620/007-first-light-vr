// SPDX-License-Identifier: GPL-3.0-or-later
#include "letterbox_policy.hpp"
#include "arrival_title.hpp"
#include "underwater.hpp"
#include "choice_signal.hpp"
#include "yacht_checkpoint.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace flvr::letterbox;
namespace {
void expect(bool condition,const char* reason) {
    if(!condition)throw std::runtime_error(reason);
}
void roundView() {
    ApertureGrid mask{}, dark{}, two{}, square{}, slit{};
    for(int y=0;y<int(apertureRows);++y){
        for(int x=0;x<int(apertureColumns);++x){
            const int dx=x-53,dy=y-18;
            if(dx*dx+dy*dy<=36)mask[y][x]=54;
            if(dx*dx+dy*dy<=36||(x-10)*(x-10)+dy*dy<=36)two[y][x]=54;
            if(dx>=-5&&dx<=5&&dy>=-5&&dy<=5)square[y][x]=54;
            if(x>=18&&x<45&&y>=17&&y<=19)slit[y][x]=54;
        }
    }
    mask[32][37]=18; // Sparse text stays separate from the view.
    expect(round_view(mask),"Round view missed");
    expect(!round_view(dark)&&!round_view(two)&&!round_view(square)&&!round_view(slit),
           "Blank frame, two windows, square or stripe routed as a round view");
    Grid edges{},full{};
    for(auto& row:full)row.fill(80);
    Detector detector;
    detector.advance(1,100,true,33);
    detector.observe(1,1,2000,2000,1920,1080,edges,&mask);
    detector.advance(1,2000);
    expect(!detector.awaitingFull()&&detector.round_view_active(),"Round view did not hold theatre after startup");
    detector.observe(1,2,2130,2130,1920,1080,edges,&dark);
    expect(detector.active(),"One dark frame removed theatre");
    for(unsigned i=0;i<7;++i)
        detector.observe(1,3+i,2280+i*150,2280+i*150,1920,1080,full);
    expect(detector.active(),"Brief full image removed theatre");
    detector.observe(1,10,3330,3330,1920,1080,full);
    expect(!detector.active(),"Full image did not restore stereo");
    expect(detector.full_frame(3330)==10&&!detector.full_frame(3681),"Full primary freshness");
    detector.observe(1,11,3400,3400,1920,1080,edges,&dark);
    expect(!detector.full_frame(3400),"Black transition reused an old full primary");
    detector.advance(2,3450);
    detector.observe(1,11,3600,3600,1920,1080,edges,&mask);
    detector.observe(2,12,3600,3600,1920,1080,edges);
    expect(!detector.active(),"Stale sample or SteamVR path enabled round view");
}
void openingFade() {
    Grid blank{},film{},dim{},bright{};
    ApertureGrid scope{},black{},cabin{},submerged{},outdoors{};
    for(int y=0;y<int(apertureRows);++y)for(int x=0;x<int(apertureColumns);++x){
        if((x-53)*(x-53)+(y-18)*(y-18)<=36)scope[y][x]=54;
        if(y>=4&&y<32)cabin[y][x]=48;
    }
    for(unsigned i=4;i<=7;++i)film[i].fill(48);
    for(auto& row:dim)row.fill(24);
    for(auto& row:bright)row.fill(90);
    for(auto& row:submerged)row.fill(24);
    for(auto& row:outdoors)row.fill(90);
    for(unsigned i=2;i<9;++i)black[2][i]=submerged[2][i]=230;
    Detector d;
    unsigned t=100,serial=0;
    auto sample=[&](const Grid& grid,const ApertureGrid& image,unsigned n) {
        for(unsigned i=0;i<n;++i){
            d.advance(1,t+15);
            d.observe(1,++serial,t,t+15,1920,1080,grid,&image);
            t+=150;
        }
    };
    auto begin=[&]{
        d={};
        sample(blank,scope,3);
        sample(film,cabin,12);
        sample(blank,black,85);
        expect(d.active(),"Opening blackout exposed the background camera");
    };
    begin();
    sample(dim,submerged,340);
    expect(d.active(),"Dim underwater image exposed the camera");
    sample(bright,outdoors,7);
    expect(d.active(),"Brief light released the opening");
    sample(bright,outdoors,1);
    expect(!d.active(),"Sustained light did not restore stereo");
    sample(film,cabin,4);sample(blank,black,50);
    expect(!d.active(),"Consumed opening guard leaked into an ordinary fade");
    begin();sample(dim,submerged,525);
    expect(!d.active(),"Opening guard survived its upper bound");
    begin();d.advance(1,t+750);
    expect(!d.active(),"Stale readbacks kept the opening guard");
    begin();d.advance(2,t+50,true);
    expect(!d.active(),"Opening guard leaked across sessions");
    d={};sample(blank,scope,3);sample(blank,black,50);
    expect(!d.active(),"Scope without a confirmed film extended a blackout");
    d={};sample(film,cabin,4);sample(blank,black,50);
    expect(!d.active(),"Film without a scope extended a blackout");
    d={};sample(blank,scope,3);sample(film,cabin,4);sample(dim,submerged,10);
    expect(!d.active(),"Dim gameplay without a blackout never released");
}
void yachtIdentity() {
    struct Slot {
        unsigned generation;
        unsigned GetGeneration() const {return generation;}
    } slots[]{{1},{7}};
    struct Type {std::uint64_t unused,id;} type{0,yachtStart};
    struct Object {const Type* indirect;std::intptr_t tag;} object{&type,reinterpret_cast<std::intptr_t>(&type)};
    struct Ref {
        struct {void* m_pObj;unsigned m_EntityIndex,m_Validation;std::uint64_t m_Packed;} m_entityRef;
        void* m_pInterfaceRef;
    } ref{{&object.tag,1,7,42},&object};
    unsigned reads{},fail{},replace{};
    const auto matches=[&] {
        reads=0;
        return yacht_checkpoint<Ref,Slot,Type>(&ref,slots,offsetof(Type,id),
            [&](const void* address,std::size_t offset,auto& result){
                if(++reads==fail)return false;
                if(reads==replace)++ref.m_entityRef.m_Packed;
                std::memcpy(&result,static_cast<const std::byte*>(address)+offset,sizeof(result));
                return true;
            });
    };
    expect(matches()==Checkpoint::yacht,"Direct checkpoint missed");
    type.id=cloverIntro;
    expect(matches()==Checkpoint::underwater,"Clover intro missed");
    type.id=cloverWater;
    expect(matches()==Checkpoint::underwater,"Clover water corridor missed");
    type.id=0x525BDFEF4C9B6E4Dull;
    expect(matches()==Checkpoint::other,"Shoreline qualified for the water hold");
    type.id=basicIntro;
    expect(matches()==Checkpoint::arrival,"Basic training arrival missed");
    type.id=meetMonroe;
    expect(matches()==Checkpoint::arrival,"First playable checkpoint missed");
    type.id=0x1BD70E55EA11B29Cull;
    expect(matches()==Checkpoint::other,"Second training section selected arrival");
    type.id=holdingCellsStart;
    expect(matches()==Checkpoint::titled,"Holding cells checkpoint missed");
    type.id=nightclubStart;
    expect(matches()==Checkpoint::titled,"Nightclub checkpoint missed");
    type.id=pepperStart;
    expect(matches()==Checkpoint::pepper,"Night drive checkpoint missed");
    type.id=officeStart;
    expect(matches()==Checkpoint::office,"Office checkpoint missed");
    ChoiceSignal office;
    publish_checkpoint(office,8,100,matches(),Checkpoint::office);
    expect(office.active(8,350)&&!office.active(9,350)&&!office.active(8,351),"Office checkpoint freshness");
    type.id=maltaStart;
    publish_checkpoint(office,8,200,matches(),Checkpoint::office);
    expect(!office.active(8,200),"Office signal survived entry into training");
    expect(matches()==Checkpoint::training,"Malta checkpoint missed");
    ChoiceSignal intro,play;
    auto reportTraining=[&](Checkpoint state,std::uint64_t now){
        publish_checkpoint(intro,8,now,state,Checkpoint::training);
        publish_checkpoint(play,8,now,state,Checkpoint::trainingPlay);
    };
    reportTraining(matches(),210);
    expect(intro.active(8,210)&&!play.active(8,210),"Intro signal contaminated by play");
    type.id=maltaPostCine;
    expect(matches()==Checkpoint::trainingPlay,"Malta playable checkpoint missed");
    reportTraining(matches(),250);
    expect(!intro.active(8,250)&&play.active(8,250),"Post-film checkpoint rearmed the film");
    reportTraining(Checkpoint::unknown,430);
    expect(!play.active(9,470)&&play.active(8,500)&&!play.active(8,501),"Play freshness");
    reportTraining(matches(),520);
    type.id=maltaPostCine+1;
    reportTraining(matches(),530);
    expect(!intro.active(8,530)&&!play.active(8,530),"Other checkpoint retained night signal");
    type.id=iceFinale;
    expect(matches()==Checkpoint::ice,"Ice finale checkpoint missed");
    ChoiceSignal ice;
    publish_checkpoint(ice,7,300,matches(),Checkpoint::ice);
    expect(ice.active(7,301)&&!ice.active(8,301)&&!ice.active(7,551),"Ice checkpoint freshness");
    type.id=yachtStart;
    publish_checkpoint(ice,7,330,matches(),Checkpoint::ice);
    expect(!ice.active(7,330),"Yacht incorrectly delayed by ice finale");
    object.tag=1-2*static_cast<std::intptr_t>(offsetof(Object,tag));
    expect(matches()==Checkpoint::yacht,"Relative checkpoint missed");
    const auto count=reads;
    for(fail=1;fail<=count;++fail)expect(matches()==Checkpoint::unknown,"Incomplete checkpoint snapshot accepted");
    fail=0;
    replace=count;
    expect(matches()==Checkpoint::unknown,"Changing checkpoint accepted");
    replace=0;
    type.id=0x9CFA5EEFB66A5C59ull;
    expect(matches()==Checkpoint::other,"Playable shoreline held theatre");
    type.id=yachtStart;
    ++slots[1].generation;
    expect(matches()==Checkpoint::unknown,"Stale checkpoint slot accepted");
    --slots[1].generation;
    ref.m_entityRef.m_EntityIndex=~0u;
    expect(matches()==Checkpoint::unknown,"Invalid checkpoint slot accepted");
    ref.m_entityRef.m_EntityIndex=1;
    ref.m_pInterfaceRef=nullptr;
    expect(matches()==Checkpoint::unknown,"Empty checkpoint accepted");
    ChoiceSignal signal;
    publish_checkpoint(signal,1,500,Checkpoint::unknown);
    expect(!signal.active(1,500),"Missing evidence created a hold");
    publish_checkpoint(signal,1,600,Checkpoint::yacht);
    publish_checkpoint(signal,1,825,Checkpoint::unknown);
    expect(signal.active(1,850)&&!signal.active(2,850)&&!signal.active(1,851),"Bad missed-poll lifetime");
    publish_checkpoint(signal,1,900,Checkpoint::yacht);
    publish_checkpoint(signal,1,940,Checkpoint::other);
    expect(!signal.active(1,940),"Confirmed exit did not release theatre");
    publish_checkpoint(signal,1,1000,Checkpoint::yacht);
    publish_checkpoint(signal,0,1001,Checkpoint::unknown);
    expect(!signal.active(1,1001),"Inactive scene retained checkpoint");
    expect(!yacht_hold(true,false,true,false),"Started without original picture");
    expect(yacht_hold(true,true,false,false),"Missed first confirmed picture");
    expect(yacht_hold(true,false,true,true),"Delayed primary sample released a live conversation");
    expect(!yacht_hold(true,false,false,true),"Reused an old swap chain");
    expect(!yacht_hold(false,true,true,true),"Kept a stale checkpoint on a fresh picture");
    signal.publish(2,2000,true);
    expect(signal.fresh(2,[&]{signal.publish(2,2001,true);return 2000ull;}),
           "Concurrent signal refresh appeared to come from the future");
    expect(!signal.fresh(2,[&]{signal.publish(3,2002,true);return 2002ull;}),
           "Session changed while reading the clock");
}
void dialogueChoices() {
    ChoiceSignal signal;
    signal.publish(1,100,true);
    expect(!signal.active(1,99)&&signal.active(1,100)&&signal.active(1,350)&&
           !signal.active(1,351)&&!signal.active(2,100),"Stale or wrong-session conversation signal");
    signal.publish(1,400,true);
    signal.publish(1,405,false);
    expect(!signal.active(1,406),"Hidden choices held theatre");
    signal.publish(2,500,true);
    expect(!signal.active(1,500)&&signal.active(2,500),"Wrong live choice generation");
    signal.publish(0,0,false);
    expect(!signal.active(2,501)&&!signal.active(0,501),"Signal survived scene clear");
    Grid full{},wide{};
    for(auto& row:full)row.fill(100);
    for(unsigned i=4;i<8;++i)wide[i].fill(55);
    ApertureGrid aperture{};
    Detector d;
    auto sample=[&](unsigned n,unsigned t,bool choices,const Grid& picture) {
        d.advance(1,t);
        d.observe(1,n,t,t,1920,1080,picture,&aperture,choices);
    };
    sample(1,100,true,full);
    expect(!d.recent_primary(99)&&d.recent_primary(450)&&!d.recent_primary(451),"Primary freshness window");
    d.observe(1,1,250,250,1920,1080,full,&aperture,true);
    d.observe(1,2,300,250,1920,1080,full,&aperture,true);
    d.observe(1,2,250,650,1920,1080,full,&aperture,true);
    expect(!d.active(),"Duplicate, future or late choice sample");
    sample(3,650,true,full);
    expect(!d.active(),"Old choice carried across missing samples");
    sample(4,800,false,full);
    sample(5,950,true,full);
    expect(!d.active(),"Single choice frame interrupted gameplay");
    sample(6,1100,true,full);
    expect(d.choices_active(),"Bright full-frame choices did not restore theatre");
    for(unsigned i=1;i<=7;++i)sample(6+i,1100+150*i,false,full);
    expect(d.active()&&!d.choices_active(),"Early release after choices");
    sample(14,2300,false,full);
    expect(!d.active(),"Ordinary full frame did not restore stereo");
    sample(15,2450,false,wide);
    sample(16,2600,false,wide);
    for(unsigned i=1;i<=7;++i)sample(16+i,2600+150*i,false,full);
    sample(24,3800,true,full);
    expect(d.active()&&!d.choices_active(),"First keycap sample exposed a live pair");
    sample(25,3950,true,full);
    expect(d.choices_active(),"Confirmed prompt lost on widescreen transition");
    d.advance(1,4601);
    expect(!d.active(),"Stale choices stayed latched");
    sample(26,4750,true,full);
    d.advance(2,4900);
    expect(!d.recent_primary(4900),"Old primary authorized a new conversation");
    d.observe(1,27,4900,4900,1920,1080,full,&aperture,true);
    d.observe(2,28,5050,5050,1920,1080,full,&aperture,true);
    d.observe(2,29,5200,5200,1280,720,full,&aperture,true);
    d.observe(2,30,5350,5350,1280,720,full,nullptr,true);
    expect(!d.active(),"Choice vote crossed generation, size or legacy path");
    expect(!choice_keycaps(nullptr,nullptr,1920,1080),"Unavailable rows accepted");
    const std::uint8_t tiny[4]{};
    expect(!choice_keycaps(tiny,tiny,1,1),"Unsupported image read");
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
void fullImageBeforeFilm() {
    // A newly loaded scene can render full-frame scenery for about a
    // second before the film starts. Keep both votes of the cut covered.
    Grid full{},wide{};
    ApertureGrid game{},film{};
    for(auto& row:full)row.fill(70);
    for(auto& row:game)row.fill(70);
    for(unsigned r=4;r<8;++r)wide[r].fill(64);
    for(unsigned r=4;r<32;++r)film[r].fill(64);
    Detector d;
    auto feed=[&](unsigned i,bool movie){
        unsigned ms=100+i*150;
        d.advance(1,ms,true,12);
        d.expectFilm();
        d.observe(1,i+1,ms,ms,1920,1080,movie?wide:full,movie?&film:&game);
    };
    for(unsigned i=0;i<8;++i){
        feed(i,false);
        expect(d.awaitingFull()&&!d.full_frame(100+i*150),"Premature stereo before opening film");
    }
    feed(8,true);
    expect(d.awaitingFull()&&!d.active(),"First wide sample exposed the scene");
    feed(9,true);
    expect(d.active(),"Opening film not confirmed");
    for(unsigned i=10;i<=17;++i)feed(i,false);
    expect(!d.active()&&!d.awaitingFull(),"Return from opening film failed");
    d={};
    for(unsigned i=0;i<10;++i)feed(i,false);
    expect(d.awaitingFull(),"Initial scene released too soon");
    feed(10,false);
    expect(!d.awaitingFull()&&!d.active()&&d.full_frame(1600)==11,"Normal game startup stayed in theatre");
    expect(!d.expectFilm(),"Late checkpoint rearmed a spent startup guard");
    d.advance(2,2000,true,13);
    expect(d.expectFilm()&&!d.expectFilm(),"Film startup not generation scoped");
    d.advance(2,3800);
    expect(!d.awaitingFull(),"Missing readback pinned the ice finale");
}
void underwaterCloseup() {
    ApertureGrid water{},black{},uniform{};
    for(auto& row:water)row.fill(7);
    for(auto& row:uniform)row.fill(55);
    for(unsigned y=6;y<18;++y)
        for(unsigned x=32;x<48;++x)water[y][x]=32;
    expect(submerged_closeup(water),"Dark scripted close-up missed");
    expect(!submerged_closeup(black)&&!submerged_closeup(uniform),"Uniform scenes qualified");
    auto wide=water;
    for(unsigned y=0;y<4;++y)wide[y].fill(0);
    expect(!submerged_closeup(wide),"Letterboxed picture qualified");
    auto bright=water;
    for(unsigned y=0;y<6;++y)
        for(unsigned x=48;x<64;++x)bright[y][x]=21;
    expect(!submerged_closeup(bright),"Insufficient subject contrast qualified");
    Underwater hold;
    auto vote=[&](std::uint64_t t,const ApertureGrid& image){
        hold.advance(1,2,t,true);
        hold.observe(2,t,t,t,image);
    };
    auto trigger=[&]{
        hold={};vote(200,water);vote(350,water);
        expect(!hold.active(),"Two samples triggered the water hold");
        vote(500,water);
        expect(hold.active(),"Third consistent sample missed");
    };
    trigger();
    vote(650,black);vote(800,black);vote(950,black);
    expect(hold.active(),"Brief motion or key release lost theatre");
    for(unsigned i=4;i<=100;++i)vote(500+i*150,i<60?black:uniform);
    expect(hold.active(),"Lost theatre during the transition to the surface film");
    for(unsigned i=101;i<=107;++i)vote(500+i*150,uniform);
    expect(!hold.active(),"Continuous unrelated pictures retained the water hold");
    trigger();hold.advance(1,2,1449,true);
    expect(hold.active(),"Short readback stall broke the hold");
    hold.advance(1,2,1450,true);
    expect(!hold.active(),"Stale close-up held theatre");
    trigger();hold.advance(1,3,550,true);
    expect(!hold.active(),"Hold followed surface replacement");
    trigger();hold.advance(2,2,550,true);
    expect(!hold.active(),"Hold followed session replacement");
    trigger();hold.advance(1,2,550,false);
    hold.observe(2,600,600,600,water);
    expect(!hold.active(),"Other checkpoint retained the water hold");
    trigger();hold.advance(1,2,450,true);
    expect(!hold.active(),"Clock reversal retained the water hold");
    hold={};vote(150,water);vote(300,water);
    hold.observe(2,300,450,450,water);
    hold.observe(2,450,300,450,water);
    hold.observe(3,450,450,450,water);
    hold.observe(2,450,450,801,water);
    hold.observe(2,450,450,400,water);
    expect(!hold.active(),"Stale, duplicate or future readback counted");
    vote(750,water);
    expect(!hold.active(),"Votes survived a long observation gap");
    vote(900,water);vote(1050,water);
    expect(hold.active(),"Persistent prompt did not rearm");
    for(unsigned i=1;i<=400;++i)vote(1050+i*150,water);
    expect(hold.active(),"Sustained close-up was lost");
}
void arrivalTitle() {
    auto vote=[](ArrivalTitle& hold,std::uint64_t t,bool title=true,bool grid=true,bool full=true){
        hold.advance(9,14,t,true);
        hold.observe(14,t,t,t,grid,full,title);
    };
    ArrivalTitle hold;
    vote(hold,100);
    hold.observe(14,100,200,200,true,true,true); // repeated serial
    hold.observe(15,101,210,210,true,true,true); // other surface
    hold.observe(14,102,220,571,true,true,true); // stale
    hold.observe(14,103,230,229,true,true,true); // future
    vote(hold,350);
    expect(!hold.active(),"Bad samples counted as title evidence");
    vote(hold,500,false);
    vote(hold,650);vote(hold,800);
    vote(hold,950,true,false);
    vote(hold,1100);vote(hold,1250);
    vote(hold,1400,true,true,false);
    vote(hold,1550);vote(hold,1700);
    expect(!hold.active(),"Missing title, grid or full screen did not interrupt evidence");
    vote(hold,1850);
    expect(hold.active(),"Arrival title over live projection missed");
    vote(hold,2000,false);vote(hold,2150,false);
    expect(hold.active(),"Two blank samples flickered to stereo");
    vote(hold,2300,false);
    expect(!hold.active(),"Three clear polls did not release");
    hold.advance(9,15,2350,true);
    for(unsigned t=2400;t<3600;t+=150)hold.observe(15,t,t,t,true,true,true);
    expect(!hold.active(),"Primary recreation rearmed the same session");
    hold.advance(10,16,3700,true);
    for(unsigned t=3700;t<=4000;t+=150)hold.observe(16,t,t,t,true,true,true);
    expect(hold.active(),"New live game did not rearm");
    hold.advance(10,16,4040,false);
    expect(!hold.active(),"Hold survived checkpoint exit");
    for(int i=0;i<5;++i){
        hold={};
        vote(hold,100);vote(hold,250);
        if(i==0)hold.advance(9,14,270,false);
        if(i==1)hold.advance(9,19,270,true);
        if(i==2)hold.advance(11,14,270,true);
        vote(hold,i==3?651:400);
        if(i<4)expect(!hold.active(),"Crossed checkpoint, surface, session or gap");
        else expect(hold.active(),"Missing opening");
    }
    hold.advance(9,14,999,true);
    expect(hold.active(),"Delayed read released early");
    hold.advance(9,14,1000,true);
    expect(!hold.active(),"No timeout on missing data");
    hold={};vote(hold,100);vote(hold,160);vote(hold,220);
    expect(!hold.active(),"Unconfirmed short burst");
    vote(hold,340);
    for(unsigned t=490;t<8840;t+=150)vote(hold,t);
    expect(hold.active(),"Hard limit released early");
    hold.advance(9,14,8840,true);
    expect(!hold.active(),"Stuck title hold");
}
void titleAfterFilm() {
    Grid full{},wide{};
    ApertureGrid frame{};
    for(auto& row:full)row.fill(90);
    for(auto& row:frame)row.fill(90);
    for(unsigned i=4;i<8;++i)wide[i].fill(70);
    Detector d;
    CheckpointOpening opening;
    auto feed=[&](unsigned index,bool film,bool title=false) {
        const unsigned t=100+150*index;
        d.advance(1,t,true,4);
        opening.arm(d,3,Intro::titled);
        d.observe(1,index+1,t,t,1920,1080,film?wide:full,&frame,false,title,true);
        d.finishIntroSample(t);
        if(!d.active()&&!d.awaitingFull())opening.observeRelease(d,3,t);
    };
    // An apparent full screen followed by a long film. At 150 ms,
    // 14 polls cover both of the observed early projection times
    // relative to the original unprotected startup timeout.
    for(unsigned i=0;i<14;++i) {
        feed(i,false);
        expect(d.awaitingFull(),"Holding cell released before letterbox confirmation");
    }
    for(unsigned i=14;i<60;++i)feed(i,true);
    expect(d.active()&&!d.awaitingFull(),"Sustained film not confirmed");
    auto film=d;
    for(unsigned i=60;i<85;++i) {
        feed(i,false);
        expect(d.active()&&!d.title_visible(),"Exposed a stereo frame before the delayed title");
    }
    for(unsigned i=85;i<102;++i) {
        feed(i,false,true);
        expect(d.active()&&d.title_visible(),"Title lost before it disappeared");
    }
    feed(102,false);feed(103,false);
    expect(d.active()&&!d.full_frame(15550),"One short readback gap cut through a title");
    feed(104,false);
    expect(!d.active()&&!d.title_visible()&&d.full_frame(15700)==105,"No return to stereo after the title");
    feed(105,false,true);
    expect(!d.active()&&!d.title_visible(),"In-game lettering recalled the theatre");
    d.advance(2,16000,true,5);
    expect(!opening.arm(d,3,Intro::titled),"Resize revived a spent chapter guard");
    expect(opening.arm(d,4,Intro::titled),"New session skipped the opening");
    d=film;
    for(unsigned i=60;i<=86;++i)feed(i,false);
    expect(!d.active()&&d.full_frame(13000),"No title arrived and theatre failed to release");
    d=film;
    for(unsigned i=60;i<=118;++i)feed(i,false,true);
    expect(!d.active()&&!d.title_visible(),"Stuck positive pinned theatre");
    d=film;
    feed(60,false,true);
    d.advance(1,9800);
    d.finishIntroSample(9800);
    expect(!d.active()&&!d.title_visible(),"Stale title held theatre");
    d=film;
    feed(60,false,true);
    d.advance(1,9800);
    d.observe(1,62,9700,9800,1920,1080,full,&frame,false,true,true);
    d.finishIntroSample(9800);
    expect(d.active()&&d.title_visible(),"New title sample was dropped before poll");
    d=film;
    d.advance(2,9100,true,6);
    d.observe(1,200,9150,9150,1920,1080,full,&frame,false,true);
    expect(!d.active()&&!d.title_visible(),"Old title survived an optics change");
    d={};opening={};
    for(unsigned i=0;i<=24;++i)feed(i,false,true);
    expect(!d.active()&&d.full_frame(3700),"Skipped film delayed full-screen play indefinitely");
    expect(opening.canWatchTitle(3),"Early projection consumed title eligibility");
    for(unsigned i=25;i<=65;++i)feed(i,true);
    for(unsigned i=66;i<82;++i)feed(i,false,true);
    expect(d.active()&&d.title_visible(),"Early release disabled the subsequent long film");
    for(unsigned i=82;i<86;++i)feed(i,false);
    opening.observeTitle(d,3);
    expect(!opening.canWatchTitle(3)&&opening.canWatchTitle(4),"Title consumption not scoped to one live session");
    d={};opening={};
    for(unsigned i=0;i<5;++i)feed(i,true);
    for(unsigned i=5;i<42;++i) {
        const unsigned now=100+150*i;
        d.advance(1,now);
        d.observe(1,i+1,now,now,1920,1080,full,&frame,true,false,true);
    }
    for(unsigned i=42;i<50;++i)feed(i,false);
    expect(!d.active(),"Response prompt counted as a long opening film");
    d={};
    d.advance(1,100,true);
    d.expectFilm(Intro::titled);
    d.advance(1,1900);
    expect(d.finishIntroSample(1900)&&!d.awaitingFull(),"Missing grid extended titled opening");
    d={};
    for(unsigned i=0;i<60;++i) {
        const auto t=100+150*i;
        d.advance(1,t,true);
        d.observe(1,i+1,t,t,1920,1080,i<52?wide:full,&frame,false,true);
    }
    expect(!d.active()&&!d.title_visible(),"Unrelated chapter treated as a title opening");
}

void officeIntro() {
    Grid wide{},full{};
    ApertureGrid game{},film{};
    for(auto& row:full)row.fill(60);
    for(auto& row:game)row.fill(60);
    for(unsigned i=4;i<8;++i)wide[i].fill(60);
    for(unsigned i=4;i<32;++i)film[i].fill(60);
    Detector d;
    CheckpointOpening office;
    // Synthetic startup immediately after the primary or optics changed.
    // The first border arrives after the default 1.8 s timeout.
    auto feed=[&](unsigned i,bool movie) {
        auto now=100+150*i;
        d.advance(2,now,true,42);
        office.arm(d,7,Intro::office);
        d.observe(2,i+1,now,now,1920,1080,movie?wide:full,movie?&film:&game);
        d.finishIntroSample(now);
    };
    d.advance(1,50,true,41);
    expect(office.arm(d,7,Intro::office),"Office checkpoint did not arm");
    office.observeRelease(d,7,50);
    for(unsigned i=0;i<13;++i){
        feed(i,false);
        expect(d.awaitingFull()&&!d.full_frame(100+150*i),"Office camera visible behind the opening");
    }
    feed(13,true);
    expect(d.awaitingFull()&&!d.active(),"Released during first office border");
    for(unsigned i=14;i<=22;++i)feed(i,true);
    expect(!d.awaitingFull()&&d.active(),"Startup deadline cut through confirmed office dialogue");
    for(unsigned i=23;i<=30;++i)feed(i,false);
    expect(!d.active()&&d.full_frame(4600)==31,"Office hold blocked the night drive");
    expect(!d.expectFilm(Intro::office),"Spent office startup rearmed");
    office.observeRelease(d,7,4600);
    d.advance(3,4700,true,43);
    expect(!office.arm(d,7,Intro::office),"Office checkpoint delayed an optics change during gameplay");
    for(unsigned i=0;i<3;++i)d.observe(3,i+1,4700+150*i,4700+150*i,1920,1080,full,&game);
    expect(d.full_frame(5000)==3,"Night drive did not resume at normal speed");
    d.advance(4,5100,true,44);
    expect(!office.arm(d,0,Intro::office)&&office.arm(d,8,Intro::office),"Office hold leaked across live sessions");
    d={};office={};
    for(unsigned i=0;i<20;++i)feed(i,false);
    d.advance(2,3099);
    expect(d.awaitingFull(),"Office startup ended before its deadline");
    feed(20,false);
    expect(!d.awaitingFull()&&d.full_frame(3100)==21,"Full-frame return held beyond three seconds");
    d.advance(3,3500,true,43);d.expectFilm(Intro::office);
    d.observe(2,100,5200,5200,1920,1080,full,&game);
    d.advance(3,5300);
    expect(d.finishIntroSample(5300)&&!d.awaitingFull(),"Stale office read extended the missing-grid deadline");
    d.advance(4,5400,true,44);
    for(unsigned i=0;i<3;++i)d.observe(4,i+1,5400+150*i,5400+150*i,1920,1080,full,&game);
    expect(!d.awaitingFull(),"Ordinary scene inherited office startup");
}
void maltaIntro() {
    Grid title{},wide{},full{};
    for(unsigned i=4;i<8;++i)wide[i].fill(70);
    title=wide;
    for(unsigned i=0;i<8;++i)title[3][i]=9;
    for(auto& row:full)row.fill(70);
    expect(classify(title)==Picture::unknown,"Test needs an inconclusive title");
    ApertureGrid image{};
    for(auto& row:image)row.fill(70);
    Detector d;
    auto feed=[&](unsigned n,const Grid& grid) {
        const auto t=100+n*150;
        d.advance(1,t,true,41);
        d.expectFilm(Intro::malta);
        d.observe(1,n+1,t,t,1920,1080,grid,&image);
        d.finishIntroSample(t);
    };
    for(unsigned i=0;i<28;++i)feed(i,title);
    expect(d.awaitingFull()&&!d.active(),"Malta exposed the scene before the rooftop");
    feed(28,wide);feed(29,wide);
    expect(d.active(),"Training film not confirmed");
    for(unsigned i=30;i<=50;++i)feed(i,full);
    expect(!d.active()&&!d.awaitingFull(),"Training film did not release to gameplay");
    d={};
    for(unsigned i=0;i<=23;++i)feed(i,full);
    expect(d.awaitingFull(),"Full-frame montage leaked before the rooftop cut");
    feed(24,wide);feed(25,wide);
    expect(d.active(),"Full-to-wide training cut missed");
    d={};
    // Model the opening that briefly submitted an empty layer, then
    // exposed the wrong camera from about 3.37 to 5.43 s after the cut.
    for(unsigned i=0;i<=15;++i)feed(i,title);
    d.advance(1,100+3367);
    expect(!d.finishIntroSample(3467)&&d.awaitingFull(),"Lost theatre during title interruption");
    for(unsigned i=23;i<=35;++i)feed(i,full);
    expect(d.awaitingFull(),"Training camera leaked before the actor returned");
    feed(36,wide);feed(37,wide);
    expect(d.active(),"Rooftop did not take over from startup");
    d={};
    for(unsigned i=0;i<=47;++i)feed(i,full);
    expect(!d.awaitingFull()&&!d.active(),"Full screen held beyond the training intro");
    d={};
    for(unsigned i=0;i<47;++i)feed(i,title);
    expect(d.awaitingFull(),"Unclear title timed out early");
    d.advance(1,7100);
    expect(!d.awaitingFull()&&!d.expectFilm(Intro::malta),"Training title held indefinitely");
    d.advance(2,7200,true,41);d.expectFilm(Intro::malta);d.advance(2,9000);
    expect(d.finishIntroSample(9000)&&!d.awaitingFull(),"Missing primary extended Malta hold");
    d={};
    d.advance(1,100,true,41);d.expectFilm(Intro::malta);
    d.observe(1,1,110,110,1920,1080,full,&image);
    d.advance(1,1920);
    // A pending readback arrives after advance(), before the routing decision.
    d.observe(1,2,1830,1920,1920,1080,full,&image);
    expect(!d.finishIntroSample(1920)&&d.awaitingFull(),"Poll lost to premature timeout");
    d.advance(1,2530);
    expect(!d.finishIntroSample(2530)&&d.awaitingFull()&&!d.full_frame(2530),
           "Short training gap released the scene or certified an old frame");
    d.advance(1,3330);
    expect(!d.finishIntroSample(3330)&&d.awaitingFull(),"A 1.5 second stall exposed the roof");
    d.advance(1,3630);
    expect(d.finishIntroSample(3630)&&!d.awaitingFull()&&!d.expectFilm(Intro::malta),
           "Missing training stream pinned the screen");
    d.advance(2,3900,true,41);d.expectFilm(Intro::malta);
    d.advance(2,5700);
    d.observe(1,3,5600,5700,1920,1080,full,&image);
    d.observe(2,4,5300,5700,1920,1080,full,&image);
    d.observe(2,5,5650,5700,1920,1080,full);
    expect(d.finishIntroSample(5700)&&!d.awaitingFull(),
           "Old, late or partial readback extended Malta protection");
    d.advance(3,8000,true,41);
    for(unsigned i=0;i<=12;++i)d.observe(3,1+i,8000+i*150,8000+i*150,1920,1080,title);
    d.advance(3,9800);
    expect(!d.awaitingFull(),"Malta hold leaked to a different checkpoint");
}
void maltaTexturedMargins() {
    Grid border{};
    ApertureGrid image{};
    for(unsigned i=4;i<8;++i)border[i].fill(80);
    for(unsigned i=4;i<32;++i)image[i].fill(80);
    // A captured CTF shot had an upper border sample of 13 with bright
    // content on both sides of the image immediately inside both bars.
    border[3][17]=13;
    image[3][17]=12;
    expect(classify(border)==Picture::unknown&&!hasWideAperture(border,image),
           "Fixture must exercise the CTF-specific edges");
    expect(trainingMargins(border,image),"Textured CTF margins missed");
    auto dark=image;
    for(unsigned i=5;i<31;++i)dark[i].fill(0);
    expect(!trainingMargins(border,dark),"Two HUD stripes qualified without an interior");
    auto litBar=image;
    litBar[33][0]=17;
    expect(!trainingMargins(border,litBar),"Bright pixels outside the aperture qualified");
    auto unilateral=border;
    std::fill_n(unilateral[7].begin(),16,std::uint8_t{0});
    expect(!trainingMargins(unilateral,image),"One-sided edge qualified");
    auto misplaced=image;
    misplaced[31].fill(0);
    expect(!trainingMargins(border,misplaced),"Disagreeing lower boundaries qualified");

    auto verify=[&](Intro intro,unsigned first,bool complete,bool shouldShow) {
        Detector d;
        d.advance(1,100,true,41);
        d.expectFilm(intro);
        d.advance(1,1900);
        d.finishIntroSample(1900);
        expect(!d.awaitingFull()&&!d.active(),"No initial grid extended the startup deadline");
        auto feed=[&](unsigned serial,unsigned captured,const Grid& edges) {
            d.advance(1,captured);
            d.observe(1,serial,captured,captured,1920,1080,edges,complete?&image:nullptr);
            d.finishIntroSample(captured);
        };
        feed(1,first,border);
        expect(!d.active(),"A single noisy frame selected the theatre");
        feed(2,first+150,border);
        expect(d.active()==shouldShow&&!d.awaitingFull(),"Incorrect theatre recovery after timeout");
        if(!shouldShow)return;
        Grid gameplay{};
        for(auto& row:gameplay)row.fill(96);
        for(unsigned i=0;i<=7;++i)feed(3+i,first+300+i*150,gameplay);
        expect(!d.active()&&d.full_frame(first+1350),"Stable gameplay did not recover stereo");
    };
    verify(Intro::malta,3800,true,true);
    verify(Intro::malta,3800,false,false);
    verify(Intro::malta,7100,true,false);
    verify(Intro::office,3800,true,false);
    verify(Intro::titled,3800,true,false);
    verify(Intro::ice,3800,true,false);
}
void blackSceneChange() {
    Grid blank{},wide{},full{};
    ApertureGrid dark{},film{},game{};
    for(unsigned i=4;i<8;++i)wide[i].fill(64);
    for(unsigned i=4;i<32;++i)film[i].fill(64);
    for(auto& r:full)r.fill(64);
    for(auto& r:game)r.fill(64);
    Detector d;
    auto feed=[&](unsigned n,const Grid& grid,const ApertureGrid& image) {
        unsigned now=100+n*150;
        d.advance(1,now,true,71);
        d.observe(1,n+1,now,now,1920,1080,grid,&image);
    };
    for(unsigned n=0;n<60;++n)feed(n,blank,dark);
    expect(d.awaitingFull()&&!d.active(),"New camera appeared during verified fade");
    feed(60,wide,film);
    expect(d.awaitingFull(),"First wide frame released the loading guard");
    feed(61,wide,film);feed(62,wide,film);
    expect(d.active()&&!d.awaitingFull(),"Black-to-wide handoff failed");
    for(unsigned n=63;n<=70;++n)feed(n,full,game);
    expect(!d.active()&&!d.awaitingFull(),"Verified film did not release on gameplay");
    d={};
    for(unsigned n=0;n<40;++n)feed(n,blank,dark);
    for(unsigned n=40;n<=42;++n)feed(n,full,game);
    expect(!d.active()&&!d.awaitingFull(),"Black-to-gameplay was pinned");
    d={};
    for(unsigned n=0;n<=80;++n)feed(n,blank,dark);
    expect(!d.awaitingFull(),"Startup black became unbounded");
    d={};
    for(unsigned n=0;n<20;++n)feed(n,blank,dark);
    d.advance(1,3310);
    expect(!d.awaitingFull(),"Stale sample extended a blackout");
    d={};feed(0,blank,dark);
    for(unsigned n=1;n<=12;++n)feed(n,blank,game);
    expect(!d.awaitingFull(),"One black sample extended the ordinary hold");
    d={};
    for(unsigned n=0;n<20;++n)feed(n,blank,dark);
    d.advance(2,3100,true,72);d.advance(2,4900);
    expect(!d.awaitingFull(),"Earlier black frames transferred between cameras");
}
void shadowedDialogue() {
    Grid wide{}, dialogue{}, full{}, black{};
    ApertureGrid dialogueBoundary{}, blackBoundary{};
    for(unsigned r=4;r<8;++r)wide[r].fill(50);
    for(unsigned r=4;r<8;++r)for(unsigned x=4;x<38;++x)dialogue[r][x]=38;
    for(auto& row:full)row.fill(70);
    for(unsigned r : {4u,31u})for(unsigned x=4;x<38;++x)dialogueBoundary[r][x]=38;
    expect(classify(dialogue)==Picture::unknown && confirmsMargins(dialogue,dialogueBoundary),
           "Unexpected evidence for shadowed dialogue");
    expect(!confirmsMargins(black,blackBoundary),"A blank image confirmed dialogue margins");
    auto litMargin=dialogueBoundary;
    litMargin[3][37]=8;
    expect(!confirmsMargins(dialogue,litMargin),"Lit margin confirmed an opaque boundary");

    Detector d;
    auto sample=[&](unsigned frame,unsigned ms,const Grid& grid,const ApertureGrid* aperture=nullptr) {
        d.advance(1,ms);
        d.observe(1,frame,ms,ms,1920,1080,grid,aperture);
    };
    for(unsigned n=0;n<42;++n)sample(n+1,100+150*n,dialogue,&dialogueBoundary);
    expect(!d.active(),"Dim border-only evidence started theatre");
    sample(43,6400,wide);
    sample(44,6550,wide);
    expect(d.active(),"Confirmed cutscene did not start theatre");
    for(unsigned n=0;n<45;++n)sample(45+n,6700+150*n,dialogue,&dialogueBoundary);
    expect(d.active(),"Opaque dialogue margins lost the theatre after the wide evidence timeout");
    for(unsigned n=0;n<8;++n)sample(90+n,13450+150*n,full);
    expect(!d.active(),"Sustained full frame did not release the dialogue theatre");
}
void scrollingDossier() {
    Grid scene{},film{},game{};
    ApertureGrid aperture{};
    for(unsigned i=4;i<=7;++i)film[i].fill(90);
    for(auto& r:game)r.fill(54);
    scene=film;
    for(unsigned i=6;i<=7;++i) {
        scene[i].fill(0);
        for(unsigned x=0;x<35;++x)scene[i][x]=x<6?31:7;
    }
    scene[3][6]=6;
    aperture[4]=scene[4];aperture[31]=scene[7];
    expect(!dossierMargins(scene,aperture),"Empty dossier interior accepted");
    for(unsigned i=10;i<26;++i)aperture[i].fill(22);
    expect(dossierMargins(scene,aperture),"Scrolling dossier lost");
    auto rejected=aperture;
    rejected[35][3]=125;
    expect(!dossierMargins(scene,rejected),"Lit lower margin accepted");
    rejected=aperture;rejected[31].fill(7);
    expect(!dossierMargins(scene,rejected),"No bright pixels on lower edge");
    Detector d;
    d.advance(1,1);
    unsigned n=0;
    auto step=[&](const Grid& input){
        const auto t=100+150*n;
        d.advance(1,t);d.observe(1,++n,t,t,1920,1080,input,&aperture);
    };
    for(unsigned i=0;i<50;++i)step(scene);
    expect(!d.active(),"A one-sided dossier started a hold");
    step(film);step(film);
    for(unsigned i=0;i<90;++i)step(scene);
    expect(d.active(),"Dossier lost theatre after six seconds");
    for(unsigned i=0;i<8;++i)step(game);
    expect(!d.active(),"Dossier failed to release");
}
void dimAndSaving() {
    Grid bars{};
    ApertureGrid frame{};
    for(unsigned row=4;row<8;++row)bars[row].fill(60);
    for(unsigned row=4;row<32;++row)frame[row].fill(60);
    bars[10][61]=180;frame[32][62]=90;
    expect(classify(bars)==Picture::unknown&&hasWideAperture(bars,frame),"Save icon lost a cinematic");
    auto reject=frame;
    reject[32][62]=0;
    expect(!hasWideAperture(bars,reject),"Single bright corner accepted");
    reject[34][61]=230;
    expect(!hasWideAperture(bars,reject),"Two low rows alone treated as a spinner");
    auto rotating=bars;
    rotating[9][62]=210;
    expect(hasWideAperture(rotating,reject),"Opposite phase of save spinner lost the scene");
    reject=frame;reject[33][60]=150;
    expect(!hasWideAperture(bars,reject),"Save mask grew into the picture");
    reject=frame;reject[35][62]=160;
    expect(!hasWideAperture(bars,reject),"Bottom edge accepted a visible HUD");
    reject=frame;reject[1][61]=250;
    expect(!hasWideAperture(bars,reject),"Top bar accepted a visible HUD");
    Detector d;
    d.advance(1,1);
    d.observe(1,1,100,100,1920,1080,bars,&frame);
    expect(!d.active(),"One saving frame started theatre");
    d.observe(1,2,250,250,1920,1080,bars,&frame);
    expect(d.active(),"Second saving picture missed");
    bars={};frame={};
    for(unsigned r=4;r<8;++r){
        for(unsigned i=0;i<50;++i)bars[r][i]=i<7?18:7;
    }
    frame[4]=bars[4];frame[31]=bars[7];
    expect(!hasWideAperture(bars,frame),"Empty centre accepted as a movie");
    for(unsigned y=10;y<26;++y)for(unsigned x=20;x<32;++x)frame[y][x]=35;
    expect(hasWideAperture(bars,frame),"Dark funeral scene missed");
    auto dim=bars;
    for(unsigned r=4;r<8;++r)dim[r].fill(3);
    dim[3][23]=7;
    auto film=frame;
    film[4].fill(3);film[31].fill(3);
    expect(hasWideAperture(dim,film),"Dim edge with a faint video fringe missed");
    dim[0][5]=4;
    expect(!hasWideAperture(dim,film),"Lit outer margin mistaken for a dim movie");
    dim[0][5]=0;
    for(unsigned r=10;r<26;++r)film[r].fill(7);
    expect(!hasWideAperture(dim,film),"Uniform near-black fade accepted");
    auto oneSide=bars;
    for(unsigned i=44;i<64;++i)oneSide[7][i]=0;
    expect(!hasWideAperture(oneSide,frame),"One-sided dim boundary accepted");
    bars[10][62]=225;frame[32][61]=240;
    expect(!hasWideAperture(bars,frame),"Weak evidence combined with corner mask");
}
void darkLowerLetterbox() {
    Grid yacht{}, full{};
    ApertureGrid yachtBoundary{};
    yacht[4].fill(70);
    yacht[5].fill(70);
    for(unsigned x=0;x<25;++x)yacht[7][x]=14;
    for(unsigned x=0;x<11;++x)yacht[6][x]=19;
    yachtBoundary[4].fill(70);
    for(unsigned x=0;x<25;++x)yachtBoundary[31][x]=14;
    for(auto& row:full)row.fill(70);
    expect(classify(yacht)==Picture::unknown && hasWideAperture(yacht,yachtBoundary),
           "Dark lower row obscured the letterboxed aperture");
    auto litMargin=yachtBoundary;
    litMargin[32][2]=17;
    expect(!hasWideAperture(yacht,litMargin),"A visible pixel on the outer row confirmed letterbox");
    Detector d;
    d.advance(1,100);
    d.observe(1,1,120,120,1920,1080,yacht,&yachtBoundary);
    expect(!d.active(),"A single wide aperture bypassed corroboration");
    d.observe(1,2,270,270,1920,1080,yacht,&yachtBoundary);
    expect(d.active(),"Second wide aperture did not select theatre");
    for(unsigned i=0;i<8;++i)d.observe(1,3+i,420+150*i,420+150*i,1920,1080,full);
    expect(!d.active(),"Wide aperture prevented sustained full-screen stereo");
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
    expect(!state.allows_menu(0,0,0)&&state.allows_menu(1,0,0),"Uninitialized theatre image");
    expect(!state.change(0,1,10,true)&&!state.change(2,1,10,true)&&state.allows(10),"Manual or stale selection");
    expect(state.change(1,1,11,true)&&!state.allows(10)&&!state.allows(12),"In-flight eye accepted");
    expect(!state.allows_menu(10,1,1)&&state.allows_menu(11,1,1),"Stale original picture on entry");
    expect(!state.change(1,1,10,false)&&state.change(1,1,15,false),"Out-of-order release");
    expect(!state.allows(14)&&!state.allows(15)&&state.allows(16),"Stale eye on release");
    expect(!state.allows_menu(14,1,1)&&state.allows_menu(15,1,1),"Old dialogue on release");
    state={};
    expect(!state.allows_menu(15,1,2)&&state.allows_menu(16,2,2),"Theatre leaked across scenes");
}
}
int main()try{
    openxrStartup();
    fullImageBeforeFilm();
    officeIntro();
    titleAfterFilm();
    arrivalTitle();
    underwaterCloseup();
    maltaIntro();
    maltaTexturedMargins();
    blackSceneChange();
    yachtIdentity();
    dialogueChoices();
    roundView();
    openingFade();
    shadowedDialogue();
    darkLowerLetterbox();
    dimAndSaving();
    scrollingDossier();
    exercise();
    std::cout<<"Letterbox evidence, noise, fades, sessions, stale reads and handoff boundaries passed.\n";
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
