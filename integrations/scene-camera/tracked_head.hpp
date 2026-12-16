// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cmath>
#include <cstdint>
#include <array>

namespace flvr::preview {
// Right-handed camera-local coordinates. +X right, +Y up, -Z forward.
// Only the relative transform moves the two game cameras. The compositor
// needs the original LOCAL pose of the exact image being submitted.
struct RigidPose {
    float x{},y{},z{},w{1},tx{},ty{},tz{};
    bool normalize() noexcept {
        const float n=x*x+y*y+z*z+w*w;
        if(!std::isfinite(n)||std::abs(n-1.f)>.01f||
           !std::isfinite(tx)||!std::isfinite(ty)||!std::isfinite(tz))return false;
        const float s=1.f/std::sqrt(n);
        x*=s;y*=s;z*=s;w*=s;
        return true;
    }
    std::array<float,3> rotate(float a,float b,float c) const noexcept {
        const float u=2*(y*c-z*b),v=2*(z*a-x*c),d=2*(x*b-y*a);
        return {a+w*u+y*d-z*v,b+w*v+z*u-x*d,c+w*d+x*v-y*u};
    }
    RigidPose operator*(const RigidPose& r) const noexcept {
        const auto t=rotate(r.tx,r.ty,r.tz);
        return {w*r.x+x*r.w+y*r.z-z*r.y,w*r.y-x*r.z+y*r.w+z*r.x,
                w*r.z+x*r.y-y*r.x+z*r.w,w*r.w-x*r.x-y*r.y-z*r.z,
                tx+t[0],ty+t[1],tz+t[2]};
    }
    RigidPose inverse() const noexcept {
        RigidPose r{-x,-y,-z,w};
        const auto t=r.rotate(-tx,-ty,-tz);
        r.tx=t[0];r.ty=t[1];r.tz=t[2];return r;
    }
    void apply(float (&m)[3][4]) const noexcept {
        for(int col=0;col<4;++col){
            const auto v=rotate(m[0][col],m[1][col],m[2][col]);
            for(int row=0;row<3;++row)m[row][col]=v[row];
        }
        m[0][3]+=tx;m[1][3]+=ty;m[2][3]+=tz;
    }
};
struct HeadSample {
    RigidPose world{},relative{};
    uint64_t origin{},sample{};
    bool valid() const noexcept {return origin&&sample;}
};
struct HeadTracker {
    RigidPose neutral{};
    uint64_t origin{},sequence{};
    bool calibrated{};
    void reset() noexcept {calibrated=false;}
    HeadSample update(RigidPose world,bool gameplay,bool recenter) noexcept {
        if(!world.normalize())return {};
        if(recenter||(!calibrated&&gameplay)){
            neutral=world;calibrated=true;++origin;
        }
        if(!calibrated)return {};
        return {world,neutral.inverse()*world,origin,++sequence};
    }
};
} // namespace flvr::preview
