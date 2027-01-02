// SPDX-License-Identifier: GPL-3.0-only
#include "adapter.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
using namespace gyro4all;
struct Camera final : Engine {
    double p=0,y=0,upper=400.; int writes=0;
    const char* name() const override{return "fixture";}
    bool detect(const std::wstring&) const override{return true;}
    void configure() override{}
    EngineFrame read_frame() override{return {};}
    bool apply(double P,double Y) override{p=P; y=Y; ++writes;return true;}
    void limit_turn(double& P,double&) override{P=std::min(P,upper);}
    std::vector<ViewInfo> views() const override{return {};}
    bool view_angles(double&,double&,uintptr_t&) override{return false;}
    bool sees_menus() const override{return true;}
    std::string status_scene()const override{return {};}
};
void check(bool val){if(!val){std::fputs("contract failed\n",stderr);std::exit(1);}}
extern "C" void ncg_config(const char*,size_t);
extern "C" uint8_t ncg_mode();
extern "C" float ncg_ads_gain(bool);
extern "C" uint8_t ncg_activation();
extern "C" bool ncg_flick_config(float*,float*);
extern "C" uint8_t ncg_recenter_button();
extern "C" uint8_t ncg_backend(uint8_t*);
extern "C" bool ncg_deck_hid();
void port_update(bool,bool,bool);
void port_close();
int main(){
  Camera e;
  // Each physical binding requires exactly its own advertised capability.
  // Absence of a touchpad, click or stick must not suppress ordinary input.
  for(unsigned caps=0;caps<512;++caps) {
    for(uint8_t binding=0;binding<=9;++binding)
      check(ncg::recenter_supported(binding,caps)==(binding>=1&&binding<=8&&bool(caps&(1u<<(binding-1)))));
    check(ncg::flick_supported(caps)==bool(caps&(1u<<8)));
  }
  for(unsigned mask=0;mask<128;++mask){
    check(ncg::flick_owns(mask&1,mask&2,mask&4,mask&8,mask&16,mask&32,mask&64)==(mask==63));
  }
  for(uint8_t mode=0;mode<5;mode++) for(bool live:{false,true}) for(bool ads:{false,true}) for(bool foot:{false,true}) {
    const bool want=live && ((mode==1)||(mode==2&&ads)||(mode==3&&foot));
    check(ncg::gate(mode,live,ads,foot)==want);
  }
  // Configure through the actual deployed parser/FFI, exercise every mask
  // against all contexts while open/blocked. This also catches bit transposition.
  const char* keys[]={"gyro_custom_on_foot_aiming","gyro_custom_on_foot_not_aiming",
      "gyro_custom_vehicle_aiming","gyro_custom_vehicle_not_aiming"};
  for(uint8_t mask=0;mask<16;mask++) {
    std::string cfg="[controller]\ngyro_activation=custom\n";
    for(int i=0;i<4;i++) cfg+=std::string(keys[i])+"="+((mask&(1<<i))?"on":"off")+"\n";
    ncg_config(cfg.data(),cfg.size());
    const auto actual=ncg_activation();
    check(ncg_mode()==4 && (actual&15)==4 && (actual>>4)==mask);
    for(bool world:{false,true}) for(int context=0;context<4;context++) {
      const bool aim=context==0 || context==2, foot=context<2;
      check(ncg::gate(actual&15,world,aim,foot,actual>>4)==(world && bool(mask&(1<<context))));
      for(uint8_t preset=0;preset<4;preset++)
        check(ncg::gate(preset,world,aim,foot,mask)==(world && (preset==1 || (preset==2&&aim) || (preset==3&&foot))));
    }
  }
  // Upgrading an old config does not unexpectedly select Custom or enable vehicles.
  const char old[]="[controller]\ngyro_activation=on_foot\n";
  ncg_config(old,sizeof(old)-1);
  check(ncg_mode()==3 && (ncg_activation()>>4)==3);
  uint8_t slot=99; check(ncg_backend(&slot)==0&&slot==0&&!ncg_deck_hid());
  const char sdl_cfg[]="[controller]\ngyro_activation=on_foot\ngyro_backend=sdl3\ngyro_sdl_slot=3\n";
  ncg_config(sdl_cfg,sizeof(sdl_cfg)-1);check(ncg_backend(&slot)==2&&slot==3&&!ncg_deck_hid());
  const char deck_cfg[]="[controller]\ngyro_activation=on_foot\ngyro_backend=sdl3\ngyro_steam_deck_hid=on\n";
  ncg_config(deck_cfg,sizeof(deck_cfg)-1);check(ncg_deck_hid());
  const char deck_auto[]="[controller]\ngyro_activation=on_foot\ngyro_backend=auto\ngyro_steam_deck_hid=on\n";
  ncg_config(deck_auto,sizeof(deck_auto)-1);check(!ncg_deck_hid());
  ncg_config(old,sizeof(old)-1);check(ncg_backend(&slot)==0&&slot==0);
  float threshold=0.f,duration=0.f;
  check(!ncg_flick_config(&threshold,&duration) && threshold==.9f && duration==.1f && ncg_recenter_button()==8);
  const char unbound_cfg[]="[controller]\ngyro_activation=on_foot\nrecenter_button=unbound\n";
  ncg_config(unbound_cfg,sizeof(unbound_cfg)-1);check(ncg_recenter_button()==0);
  const char new_cfg[]="[controller]\ngyro_activation=always\nflick_stick=on\nflick_outer_threshold=0.85\nflick_duration=0.2\nrecenter_button=dpad_right\n";
  ncg_config(new_cfg,sizeof(new_cfg)-1);
  check(ncg_flick_config(&threshold,&duration) && threshold==.85f && duration==.2f && ncg_recenter_button()==5);
  const char tap_cfg[]="[controller]\ngyro_activation=on_foot\nrecenter_button=touchpad_double_tap\n";
  ncg_config(tap_cfg,sizeof(tap_cfg)-1);check(ncg_recenter_button()==8);
  const char off_cfg[]="[controller]\ngyro_activation=off\nflick_stick=on\nrecenter_button=r3\n";
  ncg_config(off_cfg,sizeof(off_cfg)-1);
  check(!ncg_flick_config(&threshold,&duration) && ncg_recenter_button()==0);
  const char invalid_cfg[]="[controller]\ngyro_activation=on_foot\nflick_stick=bogus\nflick_outer_threshold=999\nflick_duration=-2\nrecenter_button=bad\n";
  ncg_config(invalid_cfg,sizeof(invalid_cfg)-1);
  check(!ncg_flick_config(&threshold,&duration) && threshold==.95f && duration==.05f && ncg_recenter_button()==0);
  for (int mask=0;mask<32;mask++){
    EngineFrame f; f.in_game=mask&1; f.view_id=(mask&2)?2:0; f.paused=mask&4; f.cursor=mask&8; f.no_camera=mask&16;
    const int old=e.writes; const bool yes=mask==3;
    check(ncg::apply(e,f,{.5f,-.125f})==yes);
    check((e.writes-old)==(yes?1:0));
    if(yes){check(std::abs(e.y-28.6478897565)<1e-6);check(std::abs(e.p+7.161972439)<1e-6);}
  }
  EngineFrame f;f.view_id=1;f.in_game=true;
  f.zoom_fov=ZoomFov{60,90};
  check(ncg::apply(e,f,{.1f,.2f}));check(std::abs(e.p-6.61595)<.0001);
  // Feed the installed INI parser and both actual weapon states through the camera writer.
  for(const auto& [raw,gain]: {std::pair<const char*,float>{"",1.f},{"0.5",.5f},{"1.0",1.f},{"1.7",1.7f},
                              {"0.54",.5f},{"999",3.f},{"-1",.1f},{"NaN",1.f},{"bad",1.f}}) {
    std::string settings="[controller]\ngyro_activation=always\n";
    if(*raw) settings+=std::string("gyro_ads_multiplier=")+raw+"\n";
    ncg_config(settings.data(),settings.size());
    for(bool aim:{false,true}) {
      const float actual=ncg_ads_gain(aim); check(actual==(aim?gain:1.f));
      const float flick=float(std::numbers::pi/2);
      check(ncg::apply(e,f,{.1f,.2f},flick)); double old_y=e.y,old_p=e.p;
      check(ncg::apply(e,f,{.1f,.2f},flick,actual));
      const double fixed_yaw=double(flick)*180/std::numbers::pi;
      check(std::abs((e.y-fixed_yaw)-(old_y-fixed_yaw)*actual)<1e-8 &&
            std::abs(e.p-old_p*actual)<1e-8);
      if(actual==1.f) check(e.p==old_p&&e.y==old_y);
    }
  }
  // Flick yaw is an actual angle, independent of gyro's zoom adaptation.
  check(ncg::apply(e,f,{0,0},float(std::numbers::pi/2)));
  check(std::abs(e.y-90.)<.0001 && e.p==0);
  check(ncg::apply(e,f,{.1f,.2f},float(std::numbers::pi/2)));
  check(std::abs(e.y-93.30797)<.0001 && std::abs(e.p-6.61595)<.0001);
  f.zoom_fov=ZoomFov{0,90};check(ncg::zoom_scale(f)==1.);
  e.upper=3.;check(ncg::apply(e,f,{-.1f,.2f}));check(e.p==3 && e.y<0);
  check(!ncg::apply(e,f,{std::numeric_limits<float>::quiet_NaN(),0.f}));
  check(!ncg::apply(e,f,{0,0}));
  // Actual deployed bridge entry into the runtime: outside Cyberpunk, opt-in still
  // fails closed, creates no HID handles, writes no camera and no game files.
  const char cfg[]="[controller]\ngyro_activation=always"; ncg_config(cfg,sizeof(cfg)-1);
  check(ncg_mode()==1);port_update(true,false,true);port_close();check(ncg_mode()==0);
  std::puts("Custom 16 masks x 4 contexts x 2 world gates (128), presets independent of mask (512), config ABI, view flags, native limits and non-game host passed.");
}
