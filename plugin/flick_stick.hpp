// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ncg {
// x is positive right, y is positive forward. Return yaw radians, positive right.
// Reset on ownership change, lost focus, context change, disconnect, or capture failure.
// A valid neutral reading is required before a fresh engagement.
class FlickStick {
    static constexpr float pi = std::numbers::pi_v<float>;
    static constexpr float tau = 2.f*pi;
    bool armed_ = false;
    bool outer_ = false;
    float previous_ = 0.f;
    float initial_ = 0.f;
    float elapsed_ = 0.f;
    float duration_ = 0.1f;
    static float wrap(float a) { return std::remainder(a,tau); }
    static float smooth(float t) { return t*t*(3.f-2.f*t); }
    float advance(float dt) {
        if (elapsed_ >= duration_) return 0.f;
        const float old = smooth(elapsed_/duration_);
        elapsed_=std::min(duration_,elapsed_+dt);
        const float now=smooth(elapsed_/duration_);
        return initial_*(now-old);
    }
public:
    void reset() noexcept {
        armed_=outer_=false; previous_=initial_=elapsed_=0.f; duration_=0.1f;
    }
    // dt is fresh sample or tick elapsed seconds (must be in (0, 0.25]).
    // Invalid/stale sample is explicit; dt=0 also permits a sample with no time advancement.
    // A centered stick clears the latch but does not cancel an intentional in-flight flick.
    float update(float x,float y,float dt,float threshold,float duration,bool valid) noexcept {
        if (!valid || !std::isfinite(x)||!std::isfinite(y)||!std::isfinite(dt)
            || dt<0.f || dt>.25f || !std::isfinite(threshold)||!std::isfinite(duration)
            || std::abs(x)>1.01f||std::abs(y)>1.01f) {
            reset(); return 0.f;
        }
        threshold=std::clamp(threshold,.25f,.98f);
        duration=std::clamp(duration,.01f,.5f);
        const float radius=std::hypot(x,y);
        const float inner=threshold-.10f;
        if (!armed_) {
            if(radius<=inner) armed_=true;
            return 0.f;
        }
        float sweep=0.f;
        if (outer_) {
            if(radius<=inner) outer_=false;
            else {
                float a=std::atan2(x,y);
                sweep=wrap(a-previous_);
                previous_=a;
            }
        } else if(radius>=threshold) {
            const float a=std::atan2(x,y);
            previous_=a;
            outer_=true;
            // A second independent flick during the animation adds to the unapplied
            // remainder, rather than losing angular travel. Start a new smooth pulse.
            const float remainder = initial_*(1.f-smooth(elapsed_/duration_));
            initial_=remainder+wrap(a);
            elapsed_=0.f; duration_=duration;
        }
        return sweep+advance(dt);
    }
};
} // namespace ncg
