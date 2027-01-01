// SPDX-License-Identifier: GPL-3.0-only
#include "flick_stick.hpp"
#include "button_edge.hpp"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
using ncg::FlickStick;
constexpr float pi=std::numbers::pi_v<float>;
static int checks=0;
void near(float actual,float expected,const char* name,float eps=1.e-5f){
   ++checks;
   if (std::abs(actual-expected)>eps || !std::isfinite(actual)) {
       std::cerr<<name<<": got "<<actual<<", expected "<<expected<<'\n'; std::exit(1);
   }
}
float at(FlickStick& f,float degrees,float dt=.01f,float radius=1.f,bool valid=true){
    float radians=degrees*pi/180.f;
    return f.update(std::sin(radians)*radius,std::cos(radians)*radius,dt,.9f,.1f,valid);
}
float center(FlickStick& f,float dt=.01f) { return f.update(0,0,dt,.9f,.1f,true); }
int main(){
   for(float angle : std::array<float,8>{0,45,90,135,180,-45,-90,-135}) {
       FlickStick f; center(f); float sum=0;
       for(int n=0;n<12;++n)sum+=at(f,angle);
       // atan2 can choose either shortest direction at the exact 180-degree tie.
       near(angle==180?std::abs(sum):sum,angle*pi/180.f,"cardinal/diagonal");
       near(at(f,angle),0,"no held turn");
   }
   FlickStick f; near(at(f,90),0,"already deflected at enable"); center(f);
   float total=at(f,90); near(total,pi/2*.028f,"smooth first tick",2.e-5f);
   for(int i=0;i<9;++i)total+=at(f,90);
   near(total,pi/2,"90-degree flick");
   near(at(f,170),80*pi/180.f,"sweep right");
   near(at(f,-170),20*pi/180.f,"positive wrap");
   near(at(f,170),-20*pi/180.f,"negative wrap");
   near(at(f,170,.01f,.85f),0,"hysteresis");
   center(f); near(at(f,-90,.01f,.85f),0,"below threshold");
   total=at(f,-90); for(int i=0;i<10;++i) total+=center(f);
   near(total,-pi/2,"released flick finishes");
   total=at(f,90); center(f,0); total+=at(f,-45);
   for(int i=0;i<10;++i)total+=center(f);
   // The zero-time centered tick must not introduce a turn.
   near(total,pi/4,"rapid consecutive flicks");
   center(f); at(f,90); f.reset(); near(at(f,90),0,"context change cancels flick");
   center(f); at(f,90); near(at(f,90,.3f),0,"stale dt flush");
   near(at(f,90),0,"no replay after stale");
   center(f); at(f,90); near(at(f,90,.01f,1.f,false),0,"invalid sensor flush");
   near(at(f,90),0,"no replay after invalid");
   center(f); near(f.update(std::numeric_limits<float>::quiet_NaN(),0,.01f,.9f,.1f,true),0,"nonfinite");
   near(at(f,90),0,"invalid sample requires neutral");
   for(float dt : std::array<float,4>{.001f,.008f,.016f,.033f}) {
      FlickStick g; center(g,dt); float sum=0;
      for(int i=0;i<1000;++i) sum+=at(g,90,dt);
      near(sum,pi/2,"frame-rate independent");
   }
   ncg::ButtonEdgeLatch b;
   near(b.update(true,true,1),0,"held on enable");
   near(b.update(false,true,1),0,"release");
   near(b.update(true,true,1),1,"single press");
   near(b.update(true,true,1),0,"held");
   near(b.update(true,true,2),0,"new device held");
   near(b.update(false,true,2),0,"new device release");
   near(b.update(true,true,2),1,"new device press");
   near(b.update(true,false,2),0,"gate closes");
   near(b.update(true,true,2),0,"hold across gate");
   b.reset();near(b.update(false,true,2),0,"reset neutral");
   near(b.update(true,true,2),1,"reset press");
   std::cout<<checks<<" FlickStick and recenter edge checks passed\n";
}
