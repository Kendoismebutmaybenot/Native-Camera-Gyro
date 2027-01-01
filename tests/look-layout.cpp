// SPDX-License-Identifier: GPL-3.0-only
#include "look_layout.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace ncg::look_layout;
static void check(bool value,const char* what) {
    if(!value){std::fprintf(stderr,"%s\n",what);std::exit(1);}
}
int main() {
    const float fov=68.23798370361328f, pitch=32.45854187011719f;
    Fields stock{}, alternate{};
    auto read=[&](uintptr_t offset,Fields& out){out=offset==0xDA0?stock:alternate;return true;};
    // Actual 2.51 capture at rest; wrong +DA0 node was all zero.
    alternate={fov,0,0,0,0,0,0};
    check(select(fov,0,0,read)==0xD90,"actual resting graph");
    // Second actual capture after Kendo tilted right stick / released.
    stock={0,0,pitch,0,0,0,0};alternate={fov,0,pitch,0,0,0,pitch};
    check(select(fov,pitch,0,read)==0xD90,"actual moved graph");
    check(select(fov,pitch+10,0,read)==0,"unmatched camera output rejected");
    // Previous stock layout remains available, without accepting the alternative.
    stock=alternate;alternate={};
    check(select(fov,pitch,0,read)==0xDA0,"stock layout");
    alternate=stock;
    check(select(fov,pitch,0,read)==0,"ambiguous pair rejected");
    alternate={};stock[6]+=0.2f;
    check(select(fov,pitch,0,read)==0,"invalid pitch total rejected");
    stock={fov,15,pitch,0,0,15,pitch};alternate={};
    check(select(fov,pitch,15,read)==0xDA0,"seated yaw and pitch match");
    check(select(fov,pitch,32,read)==0,"unmatched seated camera yaw rejected");
    stock[0]=std::numeric_limits<float>::quiet_NaN();
    check(select(fov,pitch,15,read)==0,"nonfinite node rejected");
    check(select(fov,pitch,0,[](uintptr_t,Fields&){return false;})==0,"unreadable graph rejected");
    std::printf("10 look-layout cases passed, including the two real Cyberpunk 2.51 captures.\n");
}
