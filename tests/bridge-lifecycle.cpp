// SPDX-License-Identifier: GPL-3.0-only
// Exercise the ACTUAL Running callback using RED4ext's remove-on-true contract.
// No game executable, hardware, pointer reads or process injection.
#include <windows.h>
#include <cstdio>
#include <cstddef>
#include <cstdlib>

extern "C" void ncg_test_enter();
extern "C" void ncg_test_state(bool,bool,bool);
extern "C" bool ncg_test_tick();
extern "C" bool ncg_test_exit();
static unsigned calls=0;
static bool a=false,b=false,c=false;
void port_update(bool allowed,bool aiming,bool foot) {
  ++calls; a=allowed; b=aiming; c=foot;
}
void port_close() {}
void port_inputs_stop() {}
void port_flick_install() {}
void port_flick_state(bool,bool,bool) {}
extern "C" void ncg_config(const char*,size_t) {}
extern "C" void ncg_calibrate() {}
extern "C" unsigned char ncg_status(){return 0;}
extern "C" unsigned char ncg_mode(){return 0;}
extern "C" bool ncg_touch_recenter(bool){return false;}
static void check(bool condition, const char* description){
  if(!condition){std::fprintf(stderr,"%s\n",description);std::exit(1);}
}

int main() {
  ncg_test_enter();
  bool registered=true;
  auto run=[&]{
    // StateSystem::Run erases an entry when its callback returns true.
    if(registered && ncg_test_tick()) registered=false;
  };
  run();
  check(registered && calls==1 && !a && !b && !c, "First startup tick must not remove the hook");
  ncg_test_state(true,false,true);
  run();
  check(registered && calls==2 && a && !b && c, "Later settings/gameplay heartbeat must reach camera");
  for(unsigned i=0;i<4096;++i) {
    const bool allowed=i%3!=0,aim=i%2==0,foot=i%5!=0;
    ncg_test_state(allowed,aim,foot);run();
    check(registered && calls==3+i && a==allowed && b==(allowed&&aim) && c==(allowed&&foot), "Callback erased or heartbeat flags wrong");
  }
  ncg_test_state(true,true,true);
  Sleep(130);
  run();
  check(registered && !a && !b && !c, "Stale heartbeat must block without removing callback");
  ncg_test_state(true,true,false);run();
  check(registered && a && b && !c, "Fresh heartbeat after pause must unblock");
  check(ncg_test_exit() && !a && !b && !c, "One-shot OnExit must invalidate motion");
  std::printf("%u actual Running/Exit invocations; startup, 4096 frame transitions, stale/recovered heartbeat, and graceful exit passed.\n",calls);
}
