// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace ncg::look_layout {
// Both offsets are measured native FPP animation-state layouts.
// +0xDA0: upstream's confirmed stock graph. +0xD90: actual 2.51 graph,
// sampled at rest and after physical right-stick pitch movement.
// Never search arbitrary heap addresses or accept an ambiguous match.
inline constexpr std::array<uintptr_t,2> offsets{0xDA0,0xD90};
using Fields=std::array<float,7>; // FOV, yaw, pitch, yaw extra, pitch extra, yaw total, pitch total
static inline bool sane(const Fields& f) {
    for(float v:f) if(!std::isfinite(v)) return false;
    return f[0]>1 && f[0]<179 && std::fabs(f[1])<=181 && std::fabs(f[2])<=90;
}
static inline bool matches(const Fields& f,float cameraFov,float pitchOut,float yawOut) {
    if(!sane(f) || !std::isfinite(cameraFov) || !std::isfinite(pitchOut) || !std::isfinite(yawOut)) return false;
    return std::fabs(f[0]-cameraFov)<0.5f
        && std::fabs(f[2]-pitchOut)<2.0f
        && std::fabs(f[2]+f[4]-f[6])<0.05f
        && std::fabs(std::remainder(f[1]+f[3]-f[5],360.0f))<0.05f
        && std::fabs(std::remainder(f[5]-yawOut,360.0f))<10.0f;
}
template<class Reader>
uintptr_t select(float cameraFov,float pitchOut,float yawOut,Reader read) {
    uintptr_t matched=0;
    for(auto offset:offsets) {
        Fields f{};
        if(!read(offset,f) || !matches(f,cameraFov,pitchOut,yawOut)) continue;
        if(matched) return 0; // both pass: ambiguous, do not write
        matched=offset;
    }
    return matched;
}
}
