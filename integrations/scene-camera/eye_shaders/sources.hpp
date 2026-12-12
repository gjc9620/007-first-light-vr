// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace flvr::eye_shaders::source {
inline constexpr char linearEye[]=R"(
Texture2D<float3> colorInput : register(t0);
Texture2D<float> sharedGain : register(t1);
cbuffer Mode : register(b0) { uint graded; float referenceScale; };
float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 uv=float2((id << 1) & 2, id & 2);
    return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
float4 ps(float4 pos : SV_Position) : SV_Target {
    float3 rgb=colorInput.Load(int3(int2(pos.xy),0));
    if(graded!=0) {
        rgb=max(rgb,0)*(sharedGain.Load(int3(0,0,0))*referenceScale);
        rgb/=1+max(rgb.r,max(rgb.g,rgb.b));
    }
    return float4(rgb,1.0);
}
)";

inline constexpr char sourceWitness[]=R"(
Texture2D<float3> leftEye : register(t0);
Texture2D<float3> rightEye : register(t1);
float4 vs(uint i:SV_VertexID):SV_Position {
    float2 uv=float2((i<<1)&2,i&2);return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
uint packed(float3 v) {
    uint3 halfBits=f32tof16(v);
    return ((halfBits.x>>4)&2047) | (((halfBits.y>>4)&2047)<<11) | (((halfBits.z>>5)&1023)<<22);
}
uint2 ps(float4 pos:SV_Position):SV_Target {
    uint w,h;leftEye.GetDimensions(w,h);
    int3 cell=int3(min((uint2(pos.xy)*2+1)*uint2(w,h)/32,uint2(w-1,h-1)),0);
    return uint2(packed(leftEye.Load(cell)),packed(rightEye.Load(cell)));
})";

inline constexpr char stereoExposure[]=R"(
Texture2D<float3> leftEye : register(t0);
Texture2D<float3> rightEye : register(t1);
Texture2D<float> previous : register(t2);
cbuffer Exposure : register(b0) { float seconds; float biasEV; uint hasHistory; uint padX; uint padY; };
float4 vs(uint i:SV_VertexID):SV_Position {
    float2 corner=float2((i<<1)&2,i&2);return float4(corner*float2(2,-2)+float2(-1,1),0,1);
}
float4 ps(float4 pos:SV_Position):SV_Target {
    uint w,h;leftEye.GetDimensions(w,h);
    // A full-width fallback and its fitted version must sample identical rays.
    uint2 origin=uint2(padX,padY);
    uint2 field=uint2(w,h)-2*origin;
    float sum=0,weight=0;
    for(uint y=0;y<12;++y)for(uint x=0;x<16;++x) {
        float2 uv=(float2(x,y)+0.5)/float2(16,12);
        int3 p=int3(origin+min(uint2(uv*float2(field)),field-1),0);
        float3 c=(leftEye.Load(p)+rightEye.Load(p))*0.5;
        float lum=dot(c,float3(.2126,.7152,.0722));
        if(lum>1e-7 && lum<1e6){
            float2 centered=uv*2-1;
            float wt=1.0-.3*dot(centered,centered);
            sum+=wt*clamp(log2(lum),-18.0,10.0);weight+=wt;
        }
    }
    // Middle grey in the displayed image after the highlight roll-off. Both eyes
    // share this measurement, including when one sees a bright disocclusion.
    float old=hasHistory?clamp(previous.Load(int3(0,0,0)),1.0/256,8192.0):1.0;
    float ev=weight>0?clamp(log2(.11)+biasEV-sum/weight,-8.0,13.0):log2(old);
    if(hasHistory)ev=lerp(log2(old),ev,1-exp(-seconds*(ev<log2(old)?5.0:2.0)));
    return float4(exp2(ev),0,0,1);
}
)";

inline constexpr char screenMeter[] = R"(
Texture2D<float4> source : register(t0);
RWTexture2D<float4> outputThumb : register(u0);
cbuffer ColorTable : register(b0) { float4 table[64]; };
// A group's integer coverage weights are exact even when image and grid sizes are not multiples.
float linear8(float encoded) { uint n=(uint)round(saturate(encoded)*255);return table[n>>2][n&3]; }
groupshared float3 parts[64];
[numthreads(8,8,1)]
void cs(uint3 bin:SV_GroupID, uint3 local:SV_GroupThreadID,uint lane:SV_GroupIndex) {
    uint w,h;source.GetDimensions(w,h);
    uint2 unit=uint2(96,64), extent=uint2(w,h);
    uint2 a=bin.xy*extent, b=a+extent;
    uint2 first=a/unit, end=(b+unit-1)/unit;
    float3 sum=0;
    for(uint y=first.y+local.y;y<end.y;y+=8){
        uint wy=min(b.y,(y+1)*unit.y)-max(a.y,y*unit.y);
        for(uint x=first.x+local.x;x<end.x;x+=8){
            uint wx=min(b.x,(x+1)*unit.x)-max(a.x,x*unit.x);
            float3 c=source.Load(int3(x,y,0)).rgb;
            sum+=float(wx*wy)*float3(linear8(c.r),linear8(c.g),linear8(c.b));
        }
    }
    parts[lane]=sum;GroupMemoryBarrierWithGroupSync();
    [unroll] for(uint step=32;step;step>>=1){
        if(lane<step)parts[lane]+=parts[lane+step];
        GroupMemoryBarrierWithGroupSync();
    }
    if(lane==0)outputThumb[bin.xy]=float4(parts[0]/(float(w)*float(h)),1);
}
)";

} // namespace flvr::eye_shaders::source
