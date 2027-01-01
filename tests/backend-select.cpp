// SPDX-License-Identifier: GPL-3.0-only
#include "backend-select.hpp"
#include <cstdlib>
#include <iostream>
using namespace ncg;
int main(){
    BackendSelector b;
    for(uint8_t choice=0;choice<4;++choice)
        for(uint8_t slot=0;slot<10;++slot)
            if(effective_sdl_slot(choice,slot)!=(choice==2&&slot<=8?slot:0))return 2;
    auto check=[](bool yes){if(!yes)std::exit(1);};
    auto tick=[&](bool enabled,unsigned choice,unsigned slot,uint64_t t,bool live,SensorBackend expected,bool changed,bool direct_candidate=false,bool deck=false){
        auto before=b.current();auto d=b.update(enabled,choice,slot,t,live,direct_candidate,deck);
        check(d.previous==before&&d.current==expected&&d.restart==changed&&b.current()==expected);
    };
    tick(false,0,0,0,false,SensorBackend::Off,false);
    tick(true,0,0,10,false,SensorBackend::Direct,true);
    tick(true,0,0,1509,false,SensorBackend::Direct,false);
    tick(true,0,0,1510,false,SensorBackend::Sdl,true);
    tick(true,0,7,6510,true,SensorBackend::Sdl,false); // Auto ignores saved explicit slot
    tick(true,0,0,10000,true,SensorBackend::Sdl,false);
    tick(true,0,0,14999,false,SensorBackend::Sdl,false);
    tick(true,0,0,15000,false,SensorBackend::Sdl,false);
    tick(true,0,0,15001,false,SensorBackend::Direct,true,true);
    tick(true,0,0,16000,true,SensorBackend::Direct,false);
    tick(true,0,0,17501,true,SensorBackend::Direct,false);
    tick(true,2,3,17502,true,SensorBackend::Sdl,true);
    tick(true,2,3,27000,false,SensorBackend::Sdl,false); // explicit does not fall back
    tick(true,2,4,27001,false,SensorBackend::Sdl,true);
    tick(true,2,4,27002,false,SensorBackend::Sdl,true,false,true); // Deck opt-in restart
    tick(true,1,4,27003,true,SensorBackend::Direct,true);
    tick(true,1,4,40000,false,SensorBackend::Direct,false);
    tick(false,1,4,40001,false,SensorBackend::Off,true);
    tick(true,2,0,40002,false,SensorBackend::Sdl,true);
    b.reset();check(b.current()==SensorBackend::Off);
    std::cout<<"Backend lifecycle and Auto fallback contract passed\n";
}
