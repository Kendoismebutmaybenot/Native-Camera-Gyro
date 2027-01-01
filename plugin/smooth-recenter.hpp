// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cmath>
#include <optional>
namespace ncg {
// Return the fraction of the remaining pitch to remove, not an absolute angle.
// Re-read current camera pitch every frame. Yaw is never part of this transition.
class SmoothRecenter {
    static constexpr double duration=0.180;
    static constexpr double max_gap=0.100;
    double elapsed_=0.;
    bool active_=false;
    bool fresh_=false;
    static double ease(double t) {return t*t*(3.-2.*t);}
public:
    void start(){elapsed_=0.;active_=true;fresh_=true;}
    void cancel(){elapsed_=0.;active_=false;fresh_=false;}
    bool active()const{return active_;}
    std::optional<double> update(float dt,bool valid,bool deliberate){
        if(!active_)return std::nullopt;
        if(!valid||deliberate||!std::isfinite(dt)||dt<0.||dt>max_gap){
            cancel();return std::nullopt;
        }
        // The event frame may report time before the actual recenter press.
        // Do not integrate it, even if its delta is nonzero.
        if(fresh_){fresh_=false;return 0.;}
        if(dt==0.)return 0.;
        const double next=elapsed_+double(dt);
        if(next>=duration-1.e-8){cancel();return 1.;}
        const double before=ease(elapsed_/duration);
        const double after=ease(next/duration);
        elapsed_=next;
        // Smoothstep of elapsed time, applied as an incremental fraction of
        // whatever pitch remains. At the final sample we explicitly return 1.
        return (after-before)/(1.-before);
    }
};
}
