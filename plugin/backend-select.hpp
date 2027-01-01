// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
namespace ncg {
enum class SensorBackend:uint8_t {Off,Direct,Sdl};
struct BackendDecision {SensorBackend previous,current;bool restart;};
// Automatic never requires a manually selected slot. Retain that saved
// preference for an explicit SDL3 override rather than overwriting it.
constexpr uint8_t effective_sdl_slot(uint8_t choice,uint8_t slot) {
    return choice==2 && slot<=8 ? slot : 0;
}
// One owner at a time. Auto gives the already-tested direct HID worker
// a short opportunity before SDL; never switch while either has a live pad.
class BackendSelector {
    SensorBackend selected_=SensorBackend::Off;
    uint8_t choice_=255,slot_=255;
    bool deck_=false;
    uint64_t last_good_=0;
public:
    SensorBackend current()const{return selected_;}
    void reset(){selected_=SensorBackend::Off;choice_=slot_=255;last_good_=0;deck_=false;}
    BackendDecision update(bool enabled,uint8_t choice,uint8_t slot,uint64_t now,bool live,bool direct_candidate=false,bool deck=false){
        if(choice>2)choice=0;
        slot=effective_sdl_slot(choice,slot);
        deck=choice==2&&deck;
        const auto previous=selected_;
        bool restart=false;
        if(!enabled){
            selected_=SensorBackend::Off;choice_=choice;slot_=slot;last_good_=now;
        }else if(selected_==SensorBackend::Off || choice!=choice_ || (selected_==SensorBackend::Sdl&&(slot!=slot_||deck!=deck_))){
            selected_=choice==2?SensorBackend::Sdl:SensorBackend::Direct;
            restart=previous==selected_ && selected_==SensorBackend::Sdl && (slot!=slot_||deck!=deck_);
            last_good_=now;
        }else{
            if(live || now<last_good_)last_good_=now;
            if(choice==0&&!live){
                if(selected_==SensorBackend::Direct&&now-last_good_>=1500){
                    selected_=SensorBackend::Sdl;last_good_=now;
                }else if(selected_==SensorBackend::Sdl&&direct_candidate&&now-last_good_>=5000){
                    selected_=SensorBackend::Direct;last_good_=now;
                }
            }
        }
        choice_=choice;slot_=slot;deck_=deck;
        return {previous,selected_,restart||previous!=selected_};
    }
};
}
