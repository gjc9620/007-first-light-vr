// SPDX-License-Identifier: GPL-3.0-or-later
#include "exposure_control.hpp"
#include "reference_frame.hpp"
#include <limits>
#include <iostream>
#include <stdexcept>

using namespace flvr::preview;
static void expect(bool ok,const char* label){
    if(!ok)throw std::runtime_error(label);
}
static MeterReading value(float ev){return {std::clamp(ev,-3.f,1.5f),1.f,ev,0.f};}
static void projectionTest(){
    const std::array<float,16> matrix{
        1.5454561f,0,0,0, 0,2.7474775f,0,0, 0,0,0,-1, 0,0,.1f,0};
    auto p=PrimaryProjection::decode(matrix,11,17,9,77,300);
    expect(std::abs(p.aspect-16.f/9)<.0001f&&std::abs(p.vfov-40)<.001f,"actual projection");
    expect(p.matches(11,17,9,77,360),"matching interval");
    expect(!p.matches(11,17,9,77,401)&&!p.matches(11,17,9,77,299),"stale projection");
    expect(!p.matches(10,17,9,77,300)&&!p.matches(11,18,9,77,300)&&
           !p.matches(11,17,10,77,300)&&!p.matches(11,17,9,78,300),"cut or different interval");
    for(unsigned i=0;i<matrix.size();++i){
        auto m=matrix;m[i]=std::numeric_limits<float>::quiet_NaN();
        expect(!PrimaryProjection::decode(m,11,17,9,77,300).generation,"NaN projection");
    }
    for(unsigned i:{0,5,8,9,11,14,15}){
        auto m=matrix;m[i]=(m[i]==0.f)?.15f:0.f;
        expect(!PrimaryProjection::decode(m,11,17,9,77,300).generation,"wrong frustum");
    }
    auto frame=ReferenceFrame{true,true,77,p,reinterpret_cast<IDXGISwapChain3*>(1),
                              reinterpret_cast<ID3D12CommandQueue*>(2),1920,1080};
    expect(frame.usable(11,17,9,300),"known SDR source");
    frame.width=1500;
    expect(!frame.usable(11,17,9,300),"cropped primary");
    frame.width=1920;frame.enabled=false;
    expect(!frame.usable(11,17,9,300),"disabled");
}
static void curve(float correction,unsigned hz){
    ExposureControl c;
    float prev=0;
    uint64_t before=0,next=0;
    for(unsigned i=0;i<=hz*3;++i){
        uint64_t now=1000+1000*i/hz;
        if(now>=next){
            expect(c.observe(i+1,now-3,now,value(correction)),"consistent measurement");
            next=now+125;
        }
        float multiplier=c.tick(now);
        expect(multiplier>=.125f&&multiplier<=2.829f,"bounded scale");
        expect(!before||std::abs(c.stops()-prev)<=.004f*float(now-before)+.00001f,"bounded slew");
        if(now<1125)expect(multiplier==1.f,"single reading must not engage");
        prev=c.stops();before=now;
    }
    expect(std::abs(c.stops()-value(correction).target)<.001f,"absolute exposure convergence");
    expect(!c.observe(1,4000,4000,value(-correction)),"out-of-order");
    expect(!c.observe(9999,4000,4000,{0,0,0,1}),"black rejection");
    for(unsigned i=4001;i<6000;++i)c.tick(i);
    expect(c.stops()==0,"fallback to eye gain after rejection");
}
int main()try{
    projectionTest();
    expect(!allowReferenceMeter(true,false)&&!allowReferenceMeter(true,true),"OpenXR must ignore the experimental meter");
    expect(!allowReferenceMeter(false,false)&&allowReferenceMeter(false,true),"legacy meter opt-in");
    ReferenceFrame manual{};
    expect(manual.stereoScale(1.f)==1.f&&manual.stereoScale(.5f)==.5f,"default or legacy scale");
    manual.nightStereo=true;
    expect(std::abs(std::log2(manual.stereoScale(1.f))+2.25f)<1.e-5f,"manual EV");
    expect(manual.stereoScale(.125f)==manual.stereoScale(2.8f),"do not compound corrections");
    expect(!manual.usable(1,1,1,0),"manual grading has no primary readback");
    for(unsigned hz:{30u,60u,83u,90u,120u,144u})
        for(float ev:{-3.6f,-2.29f,-.52f,1.33f,2.6f})curve(ev,hz);
    ExposureControl c;
    for(int i=1;i<24;++i){
        const auto now=1000+i*125;
        c.observe(i,now,now,value(i%2?1.5f:-2.2f));
        expect(c.tick(now)==1.f,"opposing samples");
    }
    expect(!c.observe(30,3999,4500,value(1.f)),"delayed GPU result");
    expect(!c.observe(31,4600,4500,value(1.f)),"future timestamp");
    expect(!c.observe(32,4500,4500,{2,1,2,0}),"unclamped EV");
    expect(!c.observe(33,4500,4500,{1,1,NAN,0}),"nonfinite EV");
    c.reset();c.observe(1,5000,5000,value(1.f));c.tick(5000);
    c.observe(2,5125,5125,value(1.f));expect(c.tick(5125)>1.f,"stable correction");
    expect(c.tick(5800)==1.f,"long pause");
    c.reset();expect(c.tick(6000)==1.f,"cut or opt-out");
    std::cout<<"Projection, interval, confidence, fallback and 30 exposure curves passed.\n";
    return 0;
}catch(const std::exception& ex){std::cerr<<ex.what()<<'\n';return 1;}
