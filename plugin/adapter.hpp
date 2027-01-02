// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cmath>
#include <numbers>
#include <cstdint>
#include "engine.hpp"
namespace ncg {
struct Turn {float right,up;};
constexpr bool gate(uint8_t mode,bool world,bool aim,bool foot,uint8_t custom_mask=0){
    // Map actual player context/aim state to exactly one bit. No button or
    // trigger heuristics: the game supplies its own aim/mount state.
    const uint8_t bit = foot ? (aim ? 1 : 2) : (aim ? 4 : 8);
    return world && (mode==1 || (mode==2 && aim) || (mode==3 && foot)
        || (mode==4 && (custom_mask & bit)!=0));
}
// Only the exact native gameplay CameraX/Y reads are suppressed, never
// another input path. No camera ownership means ordinary controls.
constexpr bool flick_owns(bool requested,bool world,bool foot,bool camera,
    bool fresh_pad,bool hook_available,bool calibrating) {
    return requested&&world&&foot&&camera&&fresh_pad&&hook_available&&!calibrating;
}
// All backends use one capability layout: buttons 0..6, real touch
// contact 7, mapped right stick 8. A saved binding remains intact when
// the current physical controller cannot provide it.
constexpr bool recenter_supported(uint8_t binding,uint32_t caps) {
    return binding>=1 && binding<=8 && (caps&(1u<<(binding-1)))!=0;
}
constexpr bool flick_supported(uint32_t caps) { return (caps&(1u<<8))!=0; }
inline bool camera_ok(const gyro4all::EngineFrame& f) {
    return f.in_game && f.view_id && !f.paused && !f.cursor && !f.no_camera;
}
// The source scales the native aim angle by the game's zoom factor, not the stick
// response. Cyberpunk has a camera FOV plus an additional optical scope factor.
// tan(currentFov/2)/tan(nativeFov/2) is the angular gain for equal screen travel.
inline double zoom_scale(const gyro4all::EngineFrame& f) {
    if (!f.zoom_fov) return 1.;
    const double a=f.zoom_fov->current_vertical,b=f.zoom_fov->reference_vertical;
    if (!(a>0 && a<179 && b>0 && b<179)) return 1.;
    const double ratio=std::tan(a*std::numbers::pi/360)/std::tan(b*std::numbers::pi/360);
    return std::isfinite(ratio) && ratio>=.02 && ratio<=2. ? ratio:1.;
}
inline bool apply(gyro4all::Engine& e,const gyro4all::EngineFrame& f,Turn d,float flick_yaw=0.f,float ads_gain=1.f) {
    if (!camera_ok(f) || !std::isfinite(d.right) || !std::isfinite(d.up) || !std::isfinite(flick_yaw) || (!d.right&&!d.up&&!flick_yaw)) return false;
    // Scale only physical gyro; keep the native FOV compensation and fixed flick angles.
    const double scale=zoom_scale(f)*(180/std::numbers::pi)*ads_gain;
    double yaw=d.right*scale + double(flick_yaw)*(180/std::numbers::pi), pitch=d.up*scale;
    e.limit_turn(pitch,yaw);
    return (yaw||pitch) && e.apply(pitch,yaw);
}
}