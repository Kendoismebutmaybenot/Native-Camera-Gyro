// SPDX-License-Identifier: GPL-3.0-only
#include <windows.h>
#include <winver.h>
#include <string>
#include <vector>
#include "adapter.hpp"
#include "red.hpp"
#include "log.hpp"
#include "sensor.hpp"
extern "C" unsigned char ncg_activation();
extern "C" ncg::Turn ncg_turn(bool allow);
extern "C" void ncg_close();
namespace {
bool initialized=false, recognized=false, active=false, worker=false, adapter=false;
uint32_t last_view=0; uintptr_t last_camera=0; bool last_foot=false;
unsigned char last_activation=255, last_sensor=255;
int last_gate=-1;
ULONGLONG last_gate_log=0;
bool last_write=false;

bool foreground(){
    DWORD pid=0;
    HWND w=GetForegroundWindow();
    if (!w) return false;
    GetWindowThreadProcessId(w,&pid); return pid==GetCurrentProcessId() && !IsIconic(w);
}
bool supported(const std::wstring& file){
    auto length=GetFileVersionInfoSizeW(file.c_str(),nullptr);
    if (!length || length>16*1024*1024) return false;
    std::vector<unsigned char> info(length);
    if (!GetFileVersionInfoW(file.c_str(),0,length,info.data()))return false;
    struct Lang {WORD lang,cp;};
    Lang* tr=nullptr; UINT size=0;
    if (!VerQueryValueW(info.data(),L"\\VarFileInfo\\Translation",reinterpret_cast<void**>(&tr),&size)) return false;
    for (UINT i=0;i<size/sizeof(Lang);i++){
        wchar_t key[128]{};
        swprintf_s(key,L"\\StringFileInfo\\%04x%04x\\ProductVersion",tr[i].lang,tr[i].cp);
        wchar_t* v=nullptr; UINT n=0;
        if (!VerQueryValueW(info.data(),key,reinterpret_cast<void**>(&v),&n) || !v || !n) continue;
        std::wstring version(v,n-1);
        if(version==L"2.5" || version==L"2.50" || version==L"2.50.0" || version==L"2.51" || version==L"2.5.1") return true;
    }
    return false;
}
void init(){
    initialized=true;
    wchar_t path[32768]{};
    auto n=GetModuleFileNameW(nullptr,path,32768);
    if(!n||n>=32768) return;
    std::wstring file(path,n); const auto slash=file.find_last_of(L"\\/");
    if(slash==std::wstring::npos||_wcsicmp(file.c_str()+slash+1,L"Cyberpunk2077.exe"))return;
    gyro4all::log_open(file.substr(0,slash)+L"\\..\\..\\red4ext\\logs\\NativeCameraGyro.log");
    if(!supported(file)||!gyro4all::red::engine().detect(file)){
        gyro4all::log("Unrecognized game version or layout. Camera integration disabled."); return;
    }
    recognized=true;
    gyro4all::log("Camera integration available. Motion waits for the settings and gameplay gates.");
}
void block(){
    ncg_turn(false);
    if(active) {gyro4all::red::reset_scene();active=false;}
    last_view=0; last_camera=0;
}
}
void port_update(bool allowed,bool aiming,bool on_foot){
    if(!initialized)init();
    if(!recognized)return;
    const auto activation=ncg_activation();
    const auto m=activation&0xf, custom_mask=activation>>4;
    // The settings must have arrived before motion; the internal default stays Off.
    // Run sensor processing even when the panel is open to calibrate.
    if(activation!=last_activation) {
        gyro4all::log("Activation mode: %s", m==1?"Always":m==2?"Only while aiming":m==3?"Only while on foot":m==4?"Custom":"Off");
        if(m==4) gyro4all::log("Custom: on-foot aim %u, on-foot free %u, vehicle aim %u, vehicle free %u",
            unsigned(bool(custom_mask&1)), unsigned(bool(custom_mask&2)), unsigned(bool(custom_mask&4)), unsigned(bool(custom_mask&8)));
        last_activation=activation;
    }
    if(m&&!worker){sensor_start();worker=true;}
    const auto sensor=sensor_health();
    if(sensor!=last_sensor) {
        static const char* descriptions[]={"idle","searching for DualSense/Edge","full USB sensor reports","full Bluetooth sensor reports","controller opened but no full sensor reports"};
        gyro4all::log("Sensor: %s", sensor<5?descriptions[sensor]:"unavailable");
        last_sensor=sensor;
    }
    const bool focus=foreground();
    const int gate = !m ? 0 : !allowed ? 1 : !focus ? 2 : !ncg::gate(m,true,aiming,on_foot,custom_mask) ? 3 : 4;
    const auto now=GetTickCount64();
    if(gate!=last_gate && (last_gate<0 || now-last_gate_log>=500)) {
        static const char* states[]={"activation Off","gameplay/UI state unavailable or blocked","game not foreground","activation condition not met","open"};
        gyro4all::log("Gameplay gate: %s",states[gate]);
        last_gate=gate; last_gate_log=now;
    }
    if(gate!=4){block();return;}
    if(!adapter){gyro4all::red::engine().configure();adapter=true;}
    active=true;
    gyro4all::red::mounted(!on_foot);
    auto& e=gyro4all::red::engine();
    const auto f=e.read_frame();
    if(!ncg::camera_ok(f)){ncg_turn(false);last_view=0;return;}
    const auto camera=gyro4all::red::camera_identity();
    if(!camera){ncg_turn(false);return;}
    if(last_view!=f.view_id || last_camera!=camera || last_foot!=on_foot){ncg_turn(false); last_view=f.view_id;last_camera=camera;last_foot=on_foot;}
    const auto applied=ncg::apply(e,f,ncg_turn(true));
    if(applied && !last_write) {
        gyro4all::log("First controller motion applied to native camera.");
        last_write=true;
    }
}
void port_close(){
    if(worker) sensor_stop();
    if(adapter) gyro4all::red::close();
    ncg_close(); gyro4all::log_close();
    initialized=recognized=active=worker=adapter=false;last_view=0; last_camera=0; last_activation=last_sensor=255;last_gate=-1;last_gate_log=0;last_write=false;
}