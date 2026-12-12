// SPDX-License-Identifier: GPL-3.0-or-later
#include "driver.hpp"
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
namespace fs=std::filesystem;
template<class T> void write(const fs::path& path,const std::vector<T>& data) {
    std::ofstream f(path,std::ios::binary);f.exceptions(std::ios::badbit|std::ios::failbit);
    f.write(reinterpret_cast<const char*>(data.data()),data.size()*sizeof(T));
}
template<class T> void verify(const fs::path& path,const std::vector<T>& expected) {
    if(fs::file_size(path)!=expected.size()*sizeof(T))throw std::runtime_error("wrong output row pitch");
    std::ifstream f(path,std::ios::binary);f.exceptions(std::ios::badbit|std::ios::failbit);
    std::vector<T> actual(expected.size());f.read(reinterpret_cast<char*>(actual.data()),actual.size()*sizeof(T));
    if(actual!=expected)throw std::runtime_error("wrong output pixels: "+path.string());
}
}
void self_test(const std::filesystem::path& folder) {
    const auto in=folder/"in",out=folder/"out";fs::create_directories(in);
    const unsigned mw=11,mh=7,ew=19,eh=17;
    {std::ofstream f(in/"size.txt");f<<"11 7 19 17\n";}
    using H=std::array<uint16_t,4>;using C=std::array<uint8_t,4>;
    std::vector<uint32_t> constants{mw,mh,ew,eh,0xa5a55a5au};
    constants.resize(120);
    write(in/"constants.bin",constants);
    std::vector<C> color(mw*mh);std::vector<float> mainZ(color.size());
    std::vector<H> left(ew*eh),right(left.size());std::vector<float> lz(left.size()),rz(left.size());
    std::vector<uint32_t> flags(left.size());
    for(unsigned n=0;n<color.size();++n){color[n]={uint8_t(n*3+2),uint8_t(n+1),uint8_t(n+5),255};mainZ[n]=float(n*2+3);}
    for(unsigned n=0;n<left.size();++n){
        for(unsigned c=0;c<4;++c){left[n][c]=uint16_t(0x3000+n+31*c);right[n][c]=uint16_t(0x3800+3*n+41*c);}
        lz[n]=float(n%223);rz[n]=float((n*7+11)%249);
        auto m=(n%ew)%mw+mw*((n/ew)%mh);
        flags[n]=(uint32_t(color[m][0])|(uint32_t(mainZ[m])<<8)|(uint32_t(lz[n])<<16)|(uint32_t(rz[n])<<24))^constants[4];
    }
    write(in/"main.raw",color);write(in/"main.f32",mainZ);write(in/"left.rgba16f",left);write(in/"right.rgba16f",right);
    write(in/"left.f32",lz);write(in/"right.f32",rz);
    const auto shader=folder/"synthetic-test.hlsl";
    {std::ofstream f(shader);f.exceptions(std::ios::badbit|std::ios::failbit);f<<R"(
cbuffer Params:register(b0){uint4 dimensions;uint4 controls;uint4 pad[28];uint4 tail;};
Texture2D<float4> original:register(t0),leftEye:register(t1),rightEye:register(t2);
Texture2D<float> mainZ:register(t3),leftZ:register(t4),rightZ:register(t5);
RWTexture2D<float4> outL:register(u0),outR:register(u1);
RWTexture2D<uint> outF:register(u2);
[numthreads(8,8,1)] void main(uint3 id:SV_DispatchThreadID) {
  uint w,h,mw,mh;outL.GetDimensions(w,h);original.GetDimensions(mw,mh);
  if(id.x>=w||id.y>=h)return;
  uint2 p=id.xy,m=p%uint2(mw,mh);outL[p]=leftEye.Load(int3(p,0));outR[p]=rightEye.Load(int3(p,0));
  uint mask=(uint)round(original.Load(int3(m,0)).r*255) | ((uint)mainZ.Load(int3(m,0))<<8)
    | ((uint)leftZ.Load(int3(p,0))<<16) | ((uint)rightZ.Load(int3(p,0))<<24);
  outF[p]=mask^controls.x^controls.y^tail.z;
})";}
    dispatch_surface(shader,in,out,false);verify(out/"left.rgba16f",left);verify(out/"right.rgba16f",right);verify(out/"flags.u32",flags);
    std::cout<<"Verified 2584 FP16 components, 323 integer flags, 6 SRVs, packed rows, zero-padded b0 on WARP.\n";
}
