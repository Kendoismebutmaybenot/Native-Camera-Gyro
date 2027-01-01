// SPDX-License-Identifier: GPL-3.0-only
#include "smooth-recenter.hpp"
#include <cmath>
#include <algorithm>
#include <initializer_list>
#include <cstdio>
#include <cstdlib>
#include <limits>
void require(bool x){if(!x)std::abort();}
int main(){
    for (int fps : {30,60,120,240}) {
        for(double origin:{-90.,0.,30.,90.}) {
            ncg::SmoothRecenter r;double pitch=origin;
            float dt=1.f/fps;
            r.start();require(*r.update(dt,true,false)==0.);
            double elapsed=0;
            while(r.active()){
                double prev=pitch;auto f=r.update(dt,true,false);
                require(f.has_value() && *f>=0. && *f<=1.);
                elapsed+=dt;pitch-=pitch*(*f);
                require(std::abs(pitch)<=std::abs(prev));
                const double t=std::min(elapsed/.18,1.);
                require(std::abs(pitch-origin*(1.-t*t*(3.-2.*t)))<1.e-5);
                require(elapsed<.3);
            }
            require(pitch==0. && elapsed>=.18-1e-8 && elapsed<=.18+dt+1e-8);
            require(!r.update(dt,true,false));
        }
    }
    for(float v:{-1.f,.101f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
        ncg::SmoothRecenter r;r.start();require(!r.update(v,true,false));require(!r.active());
    }
    ncg::SmoothRecenter r;
    r.start();require(*r.update(.016f,true,false)==0.);
    require(*r.update(.016f,true,false)>0.);
    require(!r.update(.016f,false,false)&&!r.active());require(!r.update(.016f,true,false));
    r.start();require(*r.update(.016f,true,false)==0.);
    require(!r.update(.016f,true,true)&&!r.active());
    r.start();require(*r.update(0.f,true,false)==0.);
    require(*r.update(0.f,true,false)==0.);
    require(*r.update(.06f,true,false)>0.);
    r.start();require(*r.update(.05f,true,false)==0.);
    r.cancel();require(!r.update(.05f,true,false));
    std::puts("Smooth recenter: 16 frame-rate/angle trajectories, exact neutral, gate/input/reset/restart/invalid delta checks passed.");
}
