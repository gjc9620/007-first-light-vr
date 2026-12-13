// SPDX-License-Identifier: GPL-3.0-or-later
#include "night_meter.hpp"
#include "reference_frame.hpp"
#include <iostream>
#include <stdexcept>
using namespace flvr::preview;

static unsigned checks;
static void expect(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
    ++checks;
}
int main() try {
    using namespace night;
    expect(component(0)==0&&component(1)==0x1p-20f&&component(15<<6)==1.f&&
           component(30<<6)==32768.f&&component(31<<6)<0,"source unpack");
    std::array<unsigned char,36*272> codes{};
    for(unsigned y=0;y<36;++y)for(unsigned x=0;x<64;++x){
        const unsigned i=272*y+4*x;
        codes[i]=255;
        codes[i+3]=255;
    }
    auto red=primary(codes.data(),272,64,false),blue=primary(codes.data(),272,64,true);
    expect(std::abs(red.middle-.2126f)<.0001f&&std::abs(blue.middle-.0722f)<.0001f,
           "channel order or row padding");
    expect(!primary(nullptr,272,64,false).dark()&&!primary(codes.data(),252,64,false).dark(),"short row");
    Samples pair{};
    for(unsigned e=0;e<2;++e)for(unsigned i=0;i<256;++i){
        const unsigned v=15*64+((i+e*4)%8)*2;
        pair[e][i]=v|(v<<11)|((v>>1)<<22);
    }
    Levels dark{.017f,.04f};
    expect(estimate(pair,dark)<-2.f,"dark primary and lifted stereo");
    expect(!estimate(pair,{.1f,.25f})&&!estimate(pair,{.001f,.03f})&&!estimate(pair,{.02f,.02f}),
           "daylight, black cut or flat image");
    auto bad=pair;
    bad[0]=bad[1];
    expect(!estimate(bad,dark),"identical eyes");
    bad=pair;bad[1][0]=31<<6;
    expect(!estimate(bad,dark),"infinite source");
    bad=pair;
    for(auto& eye:bad)for(int y=6;y<10;++y)for(int x=4;x<12;++x)eye[y*16+x]=0;
    expect(!estimate(bad,dark),"black center");
    bad=pair;bad[0].fill(0);
    expect(!estimate(bad,dark),"one dark eye");
    Key key{1,2,3,4,1,{5,6}};
    Controller ctrl;
    ctrl.update(key,{},10,1000);
    ctrl.remember(key,10,1001,pair);
    expect(ctrl.update(key,{11,1000,dark},12,1020)==1&&ctrl.matched()==0,"cross-present reading");
    expect(ctrl.update(key,{10,1000,dark},13,1030)==1&&ctrl.matched()==10,"first sample");
    expect(ctrl.update(key,{10,1000,dark},14,1150)==1,"repeated frame counted twice");
    ctrl.remember(key,15,1151,pair);
    const float s=ctrl.update(key,{15,1150,dark},16,1170);
    expect(s<1&&s>.94f,"second sample must ramp");
    auto stable=ctrl;
    for(unsigned i=2;i<15;++i){
        const auto t=1000+150*i;
        ctrl.remember(key,10+5*i,t+5,pair);
        ctrl.update(key,{10+5*i,t,dark},11+5*i,t+20);
    }
    expect(ctrl.stops()>=-2.25f&&ctrl.stops()<-2.1f,"bounded sustained attenuation");
    auto alias=key;alias.owners[1]=5;
    auto switched=key;switched.surface++;
    auto camera=key;camera.camera++;
    auto optics=key;optics.profile++;
    auto other=key;other.scene++;
    auto owner=key;owner.owners[1]++;
    auto rig=key;rig.rig++;
    for(auto changed:{Key{},alias,switched,camera,optics,other,owner,rig}){
        auto c=ctrl;
        expect(c.update(changed,{},90,3200)==1&&c.matched()==0,"stale meter state");
    }
    for(unsigned t=3200;t<5700;t+=25)ctrl.update(key,{},100+t,t);
    expect(ctrl.stops()==0,"missing samples did not expire");
    stable.remember(key,18,1200,pair);
    stable.update(key,{18,1500,dark},19,1250);
    expect(stable.matched()==15,"future sample");
    stable.update(key,{18,1010,dark},19,1250);
    expect(stable.matched()==15,"mismatched capture time");
    expect(stable.update(key,{},20,1000)==1,"clock reversal");
    ReferenceFrame manual{};
    manual.nightStereo=true;
    expect(manual.stereoScale(.25f)==manual.stereoScale(1.f),"manual scale compounded");
    std::cout<<checks<<" night meter checks passed.\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
