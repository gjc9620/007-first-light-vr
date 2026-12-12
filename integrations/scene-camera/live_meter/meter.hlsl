// SPDX-License-Identifier: GPL-3.0-or-later
// Input primary and legacy-graded eye thumbnails are display-linear RGB.
cbuffer Frame : register(b0) {
    float projectionScale;
    float xAspectRatio;
    uint sourceWidth;
    uint sourceHeight;
    uint validProjection;
};
Texture2D<float4> primary : register(t0);
Texture2D<float3> sourceLeft : register(t1);
Texture2D<float3> sourceRight : register(t2);
Texture2D<float> legacyGain : register(t3);
Texture2D<float4> reducedLeft : register(t4);
Texture2D<float4> reducedRight : register(t5);
RWTexture2D<float4> writeLeft : register(u0);
RWTexture2D<float4> writeRight : register(u1);
RWStructuredBuffer<uint> stats : register(u2); // Counts, best transform and score.
RWStructuredBuffer<float> tileScores : register(u3);
struct Tile { float ev, chroma, overlapChroma; uint valid; }; // Valid bits 0/1: EV/overlap
RWStructuredBuffer<Tile> tiles : register(u4);
RWTexture2D<float4> result : register(u5);
SamplerState border : register(s0);
static const float3 luminance=float3(.2126,.7152,.0722);
static const float2 reducedSize=float2(384,280);
static const float stretch[5]={1,.80,1.25,.62,1.65};
static const float2 shift[9]={float2(0,0),float2(-.04,0),float2(.04,0),float2(0,-.04),float2(0,.04),
    float2(-.04,-.04),float2(.04,-.04),float2(-.04,.04),float2(.04,.04)};
float high(float3 v){return max(v.x,max(v.y,v.z));}
float low(float3 v){return min(v.x,min(v.y,v.z));}
float3 tone(float3 rgb,float gain){
    float3 v=rgb*gain;
    return all(isfinite(v)) ? v/(1+high(v)) : 0;
}
[numthreads(8,1,1)] void reset(uint i:SV_GroupIndex){stats[i]=0;}
groupshared uint count[4];
[numthreads(16,16,1)] void thumbnail(uint2 p:SV_DispatchThreadID,uint lane:SV_GroupIndex){
    if(lane<4)count[lane]=0;
    GroupMemoryBarrierWithGroupSync();
    if(all(p<uint2(384,280))){
        float gain=legacyGain.Load(int3(0,0,0));
        float2 footprint=float2(sourceWidth,sourceHeight)/reducedSize;
        float2 start=p*footprint, end=(p+1)*footprint;
        float3 l=0,r=0;
        // Exact area average for normal VR sizes. Each source sample is graded
        // before averaging to preserve the nonlinear legacy shoulder.
        if(all(footprint<=6)){
            uint2 first=uint2(floor(start)),last=min(uint2(ceil(end)),uint2(sourceWidth,sourceHeight));
            [loop] for(uint y=first.y;y<last.y;y++) {
                float wy=min(end.y,y+1.)-max(start.y,float(y));
                [loop] for(uint x=first.x;x<last.x;x++){
                    float w=wy*(min(end.x,x+1.)-max(start.x,float(x)));
                    l+=w*tone(sourceLeft.Load(int3(x,y,0)),gain);
                    r+=w*tone(sourceRight.Load(int3(x,y,0)),gain);
                }
            }
            l/=footprint.x*footprint.y;r/=footprint.x*footprint.y;
        }else{
            // Bounded estimate at unusually large source sizes.
            [unroll] for(uint y=0;y<4;y++)[unroll] for(uint x=0;x<4;x++){
                uint2 xy=min(uint2(start+footprint*((uint2(x,y)+.5)/4.)),uint2(sourceWidth-1,sourceHeight-1));
                l+=tone(sourceLeft.Load(int3(xy,0)),gain);r+=tone(sourceRight.Load(int3(xy,0)),gain);
            }
            l/=16;r/=16;
        }
        writeLeft[p]=float4(l,1);writeRight[p]=float4(r,1);
        uint nb=(uint)(high(l)<.0002)+(uint)(high(r)<.0002);
        uint nw=(uint)(low(l)>.90)+(uint)(low(r)>.90);
        if(nb)InterlockedAdd(count[2],nb);
        if(nw)InterlockedAdd(count[3],nw);
    }
    if(all(p<uint2(96,64))){
        float3 ref=primary.Load(int3(p,0)).rgb;
        if(high(ref)<.003)InterlockedAdd(count[0],1);
        if(low(ref)>.90)InterlockedAdd(count[1],1);
    }
    GroupMemoryBarrierWithGroupSync();
    if(lane<4 && count[lane])InterlockedAdd(stats[lane],count[lane]);
}
uint2 tileOrigin(uint tile){return (uint2(tile%10,tile/10)+1)*8;}
void sampleColors(uint tile,uint hyp,uint lane,out float3 ref,out float3 l,out float3 r){
    uint2 xy=tileOrigin(tile)+uint2(lane%8,lane/8);
    float2 uv=(xy+.5)/float2(96,64)-.5;
    float sc=projectionScale*stretch[hyp/9];
    float2 crop=(uv+shift[hyp%9])*float2(sc*xAspectRatio,sc)+.5;
    float2 tap=(round((crop*reducedSize-.5)*32)/32+.5)/reducedSize;
    ref=primary.Load(int3(xy,0)).rgb;
    l=reducedLeft.SampleLevel(border,tap,0).rgb;
    r=reducedRight.SampleLevel(border,tap,0).rgb;
}
bool usable(float py,float ey){return py>.003 && py<.93 && ey>.001 && ey<.955;}
groupshared float4 logs[64],squareSum[64],crossAndGood[64];
groupshared float3 gradients[64];
float correlation(float cov,float a,float b){return cov/max(sqrt(max(0,a*b)),1e-5);}
[numthreads(64,1,1)] void score(uint2 group:SV_GroupID,uint i:SV_GroupIndex){
    float3 p,l,r;sampleColors(group.x,group.y,i,p,l,r);
    float py=dot(p,luminance),ly=dot(l,luminance),ry=dot(r,luminance),ey=(ly+ry)*.5;
    float4 t=log2(.007+float4(py,ly,ry,ey));
    logs[i]=t;squareSum[i]=t*t;crossAndGood[i]=float4(t.x*t.y,t.x*t.z,t.y*t.z,usable(py,ey));
    GroupMemoryBarrierWithGroupSync();
    float2 gx=0,gy=0;
    if(i%8<7)gx=logs[i+1].xw-t.xw;
    if(i/8<7)gy=logs[i+8].xw-t.xw;
    gradients[i]=float3(gx.x*gx.y+gy.x*gy.y,gx.x*gx.x+gy.x*gy.x,gx.y*gx.y+gy.y*gy.y);
    GroupMemoryBarrierWithGroupSync();
    [unroll]for(uint stride=32;stride;stride/=2){
        if(i<stride){logs[i]+=logs[i+stride];squareSum[i]+=squareSum[i+stride];
            crossAndGood[i]+=crossAndGood[i+stride];gradients[i]+=gradients[i+stride];}
        GroupMemoryBarrierWithGroupSync();
    }
    if(i)return;
    float4 mean=logs[0]/64;
    float4 v=max(0,squareSum[0]/64-mean*mean);
    float3 c=crossAndGood[0].xyz/64-float3(mean.x*mean.y,mean.x*mean.z,mean.y*mean.z);
    float sim=min(correlation(c.x,v.x,v.y),correlation(c.y,v.x,v.z));
    float st=correlation(c.z,v.y,v.z);
    float3 edge=gradients[0];float dir=edge.x/max(sqrt(max(0,edge.y*edge.z)),.000056);
    bool ok=crossAndGood[0].w>=45 && v.x>=.0196 && v.w>=.0196 && sim>=.50 && st>=.75 && dir>.20;
    tileScores[group.y*60+group.x]=ok?.6*saturate(sim)+.4*saturate(dir):0;
}
groupshared float scores[64];
[numthreads(64,1,1)] void choose(uint i:SV_GroupIndex){
    if(i<45){
        float2 s=shift[i%9];float total=-.6*abs(log2(stretch[i/9]))-.3*(abs(sign(s.x))+abs(sign(s.y)));
        [loop]for(uint t=0;t<60;t++)total+=tileScores[i*60+t];
        scores[i]=total;
    }
    GroupMemoryBarrierWithGroupSync();
    if(i==0){uint best=0;[unroll]for(uint h=1;h<45;h++)if(scores[h]>scores[best])best=h;
        stats[4]=best;stats[5]=asuint(scores[best]);}
}
groupshared float3 rank[64];groupshared uint2 flags[64];
[numthreads(64,1,1)] void measure(uint tile:SV_GroupID,uint i:SV_GroupIndex){
    uint hyp=stats[4];float3 p,l,r;sampleColors(tile,hyp,i,p,l,r);float3 e=(l+r)*.5;
    float py=dot(p,luminance),ey=dot(e,luminance),m=high(e),den=ey-py*m;
    bool good=usable(py,ey),ok=good && den>2e-5 && py>.004 && 1-m>.01;
    float ev=log2(max(py*(1-m),1e-6)/max(den,1e-6));
    float chroma=length(p/(p.x+p.y+p.z+.006)-e/(e.x+e.y+e.z+.006));
    rank[i]=float3(ok?ev:65536,ok?chroma:65536,good?chroma:65536);flags[i]=uint2(good,ok);
    GroupMemoryBarrierWithGroupSync();
    [unroll]for(uint len=2;len<=64;len*=2){
        [unroll]for(uint stride=len/2;stride;stride/=2){
            float3 a=rank[i],b=rank[i^stride];
            bool smaller=((i&len)==0)==((i&stride)==0);
            GroupMemoryBarrierWithGroupSync();rank[i]=smaller?min(a,b):max(a,b);GroupMemoryBarrierWithGroupSync();
        }
    }
    if(i==0){
        uint2 n=0;[unroll]for(uint k=0;k<64;k++)n+=flags[k];Tile z=(Tile)0;
        if(n.y>=31 && tileScores[hyp*60+tile]>0){z.valid=1;
            float2 middle=(rank[(n.y-1)/2].xy+rank[n.y/2].xy)*.5;z.ev=middle.x;z.chroma=middle.y;}
        if(n.x>=24){z.valid|=2;z.overlapChroma=(rank[(n.x-1)/2].z+rank[n.x/2].z)*.5;}
        tiles[tile]=z;
    }
}
float quant(inout float a[60],uint n,float p){
    if(!n)return 0;
    [loop]for(uint i=1;i<n;i++){float key=a[i];int j=int(i)-1;
        [loop]while(j>=0){if(a[j]<=key)break;a[j+1]=a[j];j--;}a[j+1]=key;}
    float pos=p*(n-1);uint k=(uint)pos;return lerp(a[k],a[min(k+1,n-1)],frac(pos));
}
[numthreads(1,1,1)] void finish(){
    float colors[60],areas[60],regions[60],scratch[60];uint n=0,na=0,ng=0;
    [loop]for(uint g=0;g<12;g++){
        uint used=0;
        [loop]for(uint q=0;q<8;q++){
            uint x=(g%3)*4+q%4,y=(g/3)*2+q/4;
            if(x>0 && x<11 && y>0 && y<7){
                Tile z=tiles[(y-1)*10+x-1];
                if(z.valid&1){colors[n++]=z.chroma;scratch[used++]=z.ev;}
                if(z.valid&2)areas[na++]=z.overlapChroma;
            }
        }
        if(used)regions[ng++]=quant(scratch,used,.5);
    }
    float ev=quant(regions,ng,.5);
    [loop]for(uint i=0;i<ng;i++)scratch[i]=abs(regions[i]-ev);
    float mad=quant(scratch,ng,.5),tc=quant(colors,n,.5),ac=quant(areas,na,.7);
    float score=asfloat(stats[5]),gain=legacyGain.Load(int3(0,0,0));
    uint reason=0;
    if(!validProjection || !(gain>=1./256 && gain<=8192.))reason=7;
    else if(stats[0]>96*64*.90 || stats[1]>96*64*.86 || stats[2]>384*280*2*.58 || stats[3]>384*280*2*.86)reason=1;
    else if(n<10 || ng<4 || score<6)reason=2;
    else if(abs(ev)>3.65)reason=3;
    else if(mad>((n>=16 && ng>=6 && score>=12)?.85:.65))reason=4;
    else if(tc>.16 || ac>.22)reason=5;
    else if(abs(ev)<.18)reason=6;
    result[uint2(0,0)]=float4(reason?0:clamp(ev,-3,1.5),reason?0:1,ev,reason);
}
