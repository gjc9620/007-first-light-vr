// SPDX-License-Identifier: GPL-3.0-or-later
// R/G mark provisional candidates and B holds support in primary coordinates.
#define PACKED_SHARED_REFERENCE
#define main unusedEstimateMain
#include "restore.hlsl"
#undef main

bool supportAt(int2 at) {
    return all(at>=0) && all(at<int2(primaryViewport())) &&
        original.Load(int3(at,0)).b>.5;
}

float transferAt(int2 center) {
    float result=0;
    [branch]if(supportAt(center) &&
        supportAt(center+int2(1,0)) && supportAt(center-int2(1,0)) &&
        supportAt(center+int2(0,1)) && supportAt(center-int2(0,1))) {
        int nearest=25;
        [loop]for(int y=-4;y<=4;++y) {
            [loop]for(int x=-4;x<=4;++x) {
                int sq=x*x+y*y;
                if(sq<nearest && !supportAt(center+int2(x,y)))nearest=sq;
            }
        }
        float weight=(sqrt(float(nearest))-1)*.25;
        result=round((weight*weight)*255)/255;
    }
    return result;
}

float3 blendFromSharedReference(int2 at,uint eye,float3 provisional) {
    float3 result=0;
    [unroll]do {
        if(any(at<1)||any(at>=int2(eyeSize)-1))break;
        float d=depthAt(eye+1,at);
        if(!valid(d))break;
        float2 reference=projectVisible(0,eye,4+eye,clipAt(at,d,eyeSize),at);
        if(reference.x<0)break;
        int2 p=int2(reference);
        float2 t=frac(reference);
        // Feather before bilinear interpolation so both eyes share the
        // same weight where they cover the same reference surface.
        float a=lerp(transferAt(p),transferAt(p+int2(1,0)),t.x);
        float b=lerp(transferAt(p+int2(0,1)),transferAt(p+int2(1,1)),t.x);
        result=lerp(a,b,t.y)*provisional;
    }while(false);
    return result;
}

[numthreads(8,8,1)]
void main(uint3 thread : SV_DispatchThreadID) {
    uint2 p=thread.xy;
    if(any(p>=eyeSize))return;
    float4 l=leftColor.Load(int3(p,0)),r=rightColor.Load(int3(p,0));
    float2 candidates=original.Load(int3(p,0)).rg;
    uint flags=0;
    const bool validFrame=acceptedScene();
    // Provisional changes came from exact RGB zero. An invalid frame
    // certificate clears these candidates and leaves every other pixel alone.
    [branch]if(candidates.r>.5){
        l.rgb=validFrame?f16tof32(f32tof16(blendFromSharedReference(int2(p),0,l.rgb))):0;
        if(any(l.rgb>0))flags|=1;
    }
    [branch]if(candidates.g>.5){
        r.rgb=validFrame?f16tof32(f32tof16(blendFromSharedReference(int2(p),1,r.rgb))):0;
        if(any(r.rgb>0))flags|=2;
    }
    leftResult[p]=l;
    rightResult[p]=r;
    decisions[p]=flags;
}
