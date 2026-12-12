// SPDX-License-Identifier: GPL-3.0-or-later
// R/G in t0 mark the provisional candidates in the two eyes.
#define PACKED_SHARED_REFERENCE
#define main unusedEstimateMain
#include "restore.hlsl"
#undef main

bool eyeSupports(uint eye,float4 source,int2 p) {
    float2 xy=projectVisibleFrom(eye+1,4+eye,eye,source,p,primaryViewport());
    bool supported=xy.x>=0;
    int2 base=max(int2(xy),0);
    [unroll]for(int y=0;y<=1;++y)
    [unroll]for(int x=0;x<=1;++x) {
        float2 mask=original.Load(int3(base+int2(x,y),0)).rg;
        supported=supported && mask[eye]>.5;
    }
    return supported;
}
[numthreads(8,8,1)]
void main(uint3 thread : SV_DispatchThreadID) {
    int2 p=int2(thread.xy);
    if(any(thread.xy>=eyeSize))return;
    uint supported=0;
    if(acceptedScene() && all(thread.xy>=1) && all(thread.xy<primaryViewport()-1)) {
        float d=depthAt(0,p);
        float4 source=clipAt(p,d,primaryViewport());
        if(interior(0,p,d) && eyeSupports(0,source,p) && eyeSupports(1,source,p))supported=1;
    }
    leftResult[p]=leftColor.Load(int3(p,0));
    rightResult[p]=rightColor.Load(int3(p,0));
    decisions[p]=supported;
}
