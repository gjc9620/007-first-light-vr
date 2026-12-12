// SPDX-License-Identifier: GPL-3.0-or-later
// Offline evaluation only. Inputs are three synchronous camera images and
// their opaque depth planes. No neighboring frame is read by this kernel.
Texture2D<float4> original : register(t0);
Texture2D<float4> leftColor : register(t1);
Texture2D<float4> rightColor : register(t2);
Texture2D<float> primaryDepth : register(t3);
Texture2D<float> leftDepth : register(t4);
Texture2D<float> rightDepth : register(t5);
RWTexture2D<float4> leftResult : register(u0);
RWTexture2D<float4> rightResult : register(u1);
RWTexture2D<uint> decisions : register(u2);

cbuffer Views : register(b0) {
    uint2 primarySize;
    uint2 eyeSize;
    uint accepted;
    uint frame;
    uint stampLeft;
    uint stampRight;
    float4 depthTerms[3]; // m32, m22, reserved
    row_major float4x4 relative[6]; // L/R->main, L->R, R->L, main->L/R
    float gain;
    float strength;
    uint primaryFrame;
    uint reserved;
}

uint2 primaryViewport() {
#ifdef PACKED_SHARED_REFERENCE
    return uint2(reserved & 0xffff,reserved >> 16);
#else
    return primarySize;
#endif
}

float depthAt(uint id,int2 p) {
    if(id==0)return primaryDepth.Load(int3(p,0));
    if(id==1)return leftDepth.Load(int3(p,0));
    return rightDepth.Load(int3(p,0));
}
float distanceAt(uint id,float d) {
    return depthTerms[id].x/(d+depthTerms[id].y);
}
bool valid(float d) {return d>0 && d<=1 && isfinite(d);}
float4 clipAt(float2 p,float z,float2 dims) {
    precise float4 result=float4((p+.5)/dims*float2(2,-2)+float2(-1,1),z,1);
    return result;
}
float2 raster(float4 clip,float2 dims) {
    precise float2 result=(clip.xy/clip.w*float2(.5,-.5)+.5)*dims-.5;
    return result;
}
bool interior(uint id,int2 p,float center) {
    float depth=distanceAt(id,center);
    float slope=.98*clamp(.012*depth,.004,.25);
    float bend=.98*clamp(.0005*depth,.001,.02);
    float maxError=depthTerms[id].x*bend/(depth*depth)+8.34465027e-7*center;
    float dx=.5*(depthAt(id,p+int2(1,0))-depthAt(id,p-int2(1,0)));
    float dy=.5*(depthAt(id,p+int2(0,1))-depthAt(id,p-int2(0,1)));
    bool ok=valid(center) && depth>.1 && depth<160;
    [unroll]for(int y=-1;y<=1;++y)
    [unroll]for(int x=-1;x<=1;++x) {
        float d=depthAt(id,p+int2(x,y));
        ok=ok && valid(d) && abs(distanceAt(id,d)-depth)<=slope &&
           abs(d-(center+dx*x+dy*y))<=maxError;
    }
    return ok;
}
// Use a single explicit result in each loop. FXC can lose the initial
// value of an inlined return across a nested variable-length loop.
float2 projectVisibleFrom(uint dest,uint forward,uint reverse,float4 src,int2 center,uint2 sourceSize) {
    float2 result=-1;
    [unroll]do {
        precise float4 c=mul(src,relative[forward]);
        if(!(c.w>0 && c.z>0 && c.z<=c.w))break;
        uint2 size=dest==0 ? primaryViewport():eyeSize;
        // Keep the multiply and add sequence stable near the extra tap threshold.
        precise float2 xy=raster(c,size);
        if(!all(xy>=1) || !all(xy<float2(size)-2))break;
        int2 base=int2(xy);
        float2 f=frac(xy);
        // Verify the adjacent footprint too when the FP32 result is at a
        // pixel boundary. Only the center four taps contribute to the depth.
        const float guard=1.0/512.0;
        int2 lo=int2(f.x<guard?-1:0,f.y<guard?-1:0);
        int2 hi=int2(f.x>1-guard?2:1,f.y>1-guard?2:1);
        if(any(base+lo<1) || any(base+hi>=int2(size)-1))break;
        bool ok=true;
        float d=0;
        [loop]for(int y=lo.y;y<=hi.y;++y)
        [loop]for(int x=lo.x;x<=hi.x;++x) {
            int2 p=base+int2(x,y);
            float tap=depthAt(dest,p);
            ok=ok && interior(dest,p,tap);
            if(x>=0 && x<=1 && y>=0 && y<=1)
                d+=tap*(x?f.x:1-f.x)*(y?f.y:1-f.y);
        }
        if(!ok)break;
        float target=distanceAt(dest,c.z/c.w);
        if(abs(distanceAt(dest,d)-target)>.98*clamp(.001*target,.002,.03))break;
        float4 back=mul(clipAt(xy,d,size),relative[reverse]);
        if(!(back.w>0 && back.z>0 && back.z<=back.w))break;
        float2 off=raster(back,sourceSize)-float2(center);
        if(dot(off,off)>.34*.34 || !all(isfinite(off)))break;
        result=xy;
    }while(false);
    return result;
}

float2 projectVisible(uint dest,uint forward,uint reverse,float4 src,int2 center) {
    return projectVisibleFrom(dest,forward,reverse,src,center,eyeSize);
}

bool acceptedScene() {
    return all(primaryViewport()>=3) && all(primaryViewport()<=primarySize) &&
        accepted==1 && frame && frame==stampLeft && frame==stampRight && frame==primaryFrame &&
        gain>=1./256 && gain<=8192 && strength>0 && strength<=1;
}

float3 decode(float3 v) {
    return (v<=.04045) ? v/12.92 : pow(abs((v+.055)/1.055),2.4);
}
float3 estimate(int2 p,uint side) {
    float3 result=0;
    [unroll]do {
        if(any(p<1) || any(p>=int2(eyeSize)-1))break;
        float d=depthAt(side+1,p);
        if(!interior(side+1,p,d))break;
        precise float4 source=clipAt(p,d,eyeSize);
        float2 mainXY=projectVisible(0,side,4+side,source,p);
        if(mainXY.x<0)break;
        // Reject outer frame, top status strip and bottom subtitle strip. This
        // does not certify the absence of an in-world icon or translucent UI.
        float2 uv=(mainXY+.5)/primarySize;
        if(any(uv<float2(.055,.14)) || any(uv>float2(.945,.90)))break;
        float2 other=projectVisible(2-side,2+side,3-side,source,p);
        if(other.x<0)break;
        bool usable=true;
        float3 refLight=0;
        float2 f=frac(mainXY);
        [unroll]for(int y=0;y<=1;++y)
        [unroll]for(int x=0;x<=1;++x) {
            int3 partner=int3(int2(other)+int2(x,y),0);
            float3 rgb=side==0 ? rightColor.Load(partner).rgb:leftColor.Load(partner).rgb;
            usable=usable && all(rgb==0);
            float3 ref=original.Load(int3(int2(mainXY)+int2(x,y),0)).rgb;
            float high=max(ref.r,max(ref.g,ref.b));
            float low=min(ref.r,min(ref.g,ref.b));
            usable=usable && high<=.52 && high-low<=.18;
            refLight+=decode(ref)*(x?f.x:1-f.x)*(y?f.y:1-f.y);
        }
        if(!usable)break;
        float edge=min(min(uv.x-.055,.945-uv.x),min(uv.y-.14,.90-uv.y));
        float peak=max(refLight.r,max(refLight.g,refLight.b));
        float attenuation=1-smoothstep(.12,.225,peak);
        float3 display=refLight*(strength*smoothstep(0,.040,edge)*attenuation);
        float top=max(display.r,max(display.g,display.b));
        if(!(top>.0005 && top<.16))break;
        float3 lifted=display/(gain*(1-top));
        if(!all(isfinite(lifted)) || any(lifted<0))break;
        result=lifted;
    }while(false);
    return result;
}

[numthreads(8,8,1)]
void main(uint3 tid : SV_DispatchThreadID) {
    uint2 p=tid.xy;
    if(any(p>=eyeSize))return;
    float4 l=leftColor.Load(int3(p,0)),r=rightColor.Load(int3(p,0));
    uint flags=0;
    if(acceptedScene()) {
        [branch] if(all(l.rgb==0)) {
            float3 value=estimate(p,0);
            if(any(value>0)){l.rgb=value;flags|=1;}
        }
        [branch] if(all(r.rgb==0)) {
            float3 value=estimate(p,1);
            if(any(value>0)){r.rgb=value;flags|=2;}
        }
    }
    leftResult[p]=l;
    rightResult[p]=r;
    decisions[p]=flags;
}
