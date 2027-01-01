// SPDX-License-Identifier: GPL-3.0-only
#include "adapter.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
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
void port_update(bool,bool,bool);
void port_close();
int main(){
  Camera e;
  for(uint8_t mode=0;mode<5;mode++) for(bool live:{false,true}) for(bool ads:{false,true}) for(bool foot:{false,true}) {
    const bool want=live && ((mode==1)||(mode==2&&ads)||(mode==3&&foot));
    check(ncg::gate(mode,live,ads,foot)==want);
  }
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
  f.zoom_fov=ZoomFov{0,90};check(ncg::zoom_scale(f)==1.);
  e.upper=3.;check(ncg::apply(e,f,{-.1f,.2f}));check(e.p==3 && e.y<0);
  check(!ncg::apply(e,f,{std::numeric_limits<float>::quiet_NaN(),0.f}));
  check(!ncg::apply(e,f,{0,0}));
  // Actual deployed bridge entry into the runtime: outside Cyberpunk, opt-in still
  // fails closed, creates no HID handles, writes no camera and no game files.
  const char cfg[]="[controller]\ngyro_activation=always"; ncg_config(cfg,sizeof(cfg)-1);
  check(ncg_mode()==1);port_update(true,false,true);port_close();check(ncg_mode()==0);
  std::puts("Game mode/focus gates, view flags, direction, zoom gain, native limits, and non-game host passed.");
}
