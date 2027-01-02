// SPDX-License-Identifier: GPL-3.0-only
#include <windows.h>
#include <winver.h>
#include <string>
#include <vector>
#include <atomic>
#include <chrono>
#include "adapter.hpp"
#include "flick_stick.hpp"
#include "button_edge.hpp"
#include "smooth-recenter.hpp"
#include "axis_tap.hpp"
#include "red.hpp"
#include "log.hpp"
#include "sensor.hpp"
#include "sdl_sensor.hpp"
#include "backend-select.hpp"
extern "C" unsigned char ncg_activation();
extern "C" ncg::Turn ncg_turn(bool allow);
extern "C" float ncg_ads_gain(bool aiming);
extern "C" void ncg_close();
extern "C" bool ncg_flick_config(float*,float*);
extern "C" uint64_t ncg_right_stick(float*,float*);
extern "C" uint64_t ncg_buttons(uint32_t*);
extern "C" uint8_t ncg_recenter_button();
extern "C" uint32_t ncg_input_capabilities();
extern "C" bool ncg_touch_recenter(bool);
extern "C" uint8_t ncg_status();
extern "C" uint8_t ncg_backend(uint8_t*);
extern "C" bool ncg_deck_hid();
namespace {
bool initialized=false, recognized=false, active=false, adapter=false;
ncg::BackendSelector sensor_backend;
ULONGLONG next_direct_probe=0;
uint32_t last_view=0; uintptr_t last_camera=0; bool last_foot=false;
unsigned char last_activation=255, last_sensor=255;
int last_gate=-1;
ULONGLONG last_gate_log=0;
bool last_write=false;
ncg::FlickStick flick;
ncg::ButtonEdgeLatch recenter_edge;
ncg::SmoothRecenter smooth_recenter;
std::chrono::steady_clock::time_point recenter_time{};
uint64_t last_stick_id=0, recenter_controller=0;
uint8_t last_recenter_button=0;
bool last_aim=false, flick_was_ready=false, turn_logged=false;
float last_threshold=0.f,last_duration=0.f;
std::chrono::steady_clock::time_point flick_time{};
struct FlickProbe {
    ULONGLONG at=0;
    ncg::camera_axes::Diagnostics baseline{};
    unsigned frames=0,mask_frames=0;
    double own_yaw=0.,own_pitch=0.,external_yaw=0.,external_pitch=0.;
    double last_pitch=0.,last_yaw=0.;
    bool last_ok=false;
    float min_x=1.f,max_x=-1.f,min_y=1.f,max_y=-1.f;
    void clear(){*this={};}
    void begin(ULONGLONG t){clear();at=t;baseline=ncg::camera_axes::diagnostics();}
    void before(float x,float y,bool owns,double pitch,double yaw,bool valid) {
        ++frames;
        if(owns)++mask_frames;
        min_x=std::min(min_x,x);max_x=std::max(max_x,x);min_y=std::min(min_y,y);max_y=std::max(max_y,y);
        if(last_ok&&valid){external_yaw+=std::remainder(yaw-last_yaw,360.);external_pitch+=pitch-last_pitch;}
    }
    void after(double before_pitch,double before_yaw,bool valid,double pitch,double yaw,bool after_ok){
        if(valid&&after_ok){own_yaw+=std::remainder(yaw-before_yaw,360.);own_pitch+=pitch-before_pitch;}
        last_ok=after_ok;last_pitch=pitch;last_yaw=yaw;
    }
    void finish(ULONGLONG now,const char* reason){
        if(!at||!frames){clear();return;}
        const auto d=ncg::camera_axes::diagnostics();
        const auto& x=d.x; const auto& y=d.y;
        gyro4all::log("Flick probe %s %llums frames %u masked %u | stick X %.2f..%.2f Y %.2f..%.2f | own yaw %.2f pitch %.2f other yaw %.2f pitch %.2f | hook X total %llu nonzero %llu blocked %llu last %.3f->%.3f; Y total %llu nonzero %llu blocked %llu last %.3f->%.3f | mask %u",
            reason,static_cast<unsigned long long>(now-at),frames,mask_frames,min_x,max_x,min_y,max_y,
            own_yaw,own_pitch,external_yaw,external_pitch,
            static_cast<unsigned long long>(x.total-baseline.x.total),static_cast<unsigned long long>(x.nonzero-baseline.x.nonzero),
            static_cast<unsigned long long>(x.masked_nonzero-baseline.x.masked_nonzero),x.last_before,x.last_after,
            static_cast<unsigned long long>(y.total-baseline.y.total),static_cast<unsigned long long>(y.nonzero-baseline.y.nonzero),
            static_cast<unsigned long long>(y.masked_nonzero-baseline.y.masked_nonzero),y.last_before,y.last_after,unsigned(d.suppressed));
        const auto& fx=d.fpp_x;const auto& fy=d.fpp_y;
        gyro4all::log("Flick FPP CameraControl | X total %llu matched %llu nonzero %llu blocked %llu last %.3f->%.3f; Y total %llu matched %llu nonzero %llu blocked %llu last %.3f->%.3f",
            static_cast<unsigned long long>(fx.total-baseline.fpp_x.total),static_cast<unsigned long long>(fx.matched-baseline.fpp_x.matched),static_cast<unsigned long long>(fx.nonzero-baseline.fpp_x.nonzero),
            static_cast<unsigned long long>(fx.masked_nonzero-baseline.fpp_x.masked_nonzero),fx.last_before,fx.last_after,
            static_cast<unsigned long long>(fy.total-baseline.fpp_y.total),static_cast<unsigned long long>(fy.matched-baseline.fpp_y.matched),static_cast<unsigned long long>(fy.nonzero-baseline.fpp_y.nonzero),
            static_cast<unsigned long long>(fy.masked_nonzero-baseline.fpp_y.masked_nonzero),fy.last_before,fy.last_after);
        clear();
    }
};
FlickProbe flick_probe;
bool flick_probe_enabled=false;

void reset_flick(){
    if(flick_probe.at)flick_probe.finish(GetTickCount64(),"gate/reset");
    ncg::camera_axes::set_suppressed(false);
    flick.reset(); last_stick_id=0; flick_was_ready=false; turn_logged=false;
    flick_time={};
}
void reset_optional(){
    reset_flick(); recenter_edge.reset(); ncg_touch_recenter(false); smooth_recenter.cancel(); recenter_time={};last_recenter_button=0;recenter_controller=0;
}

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
    // The physically confirmed input path and relays are unchanged; verbose
    // read-only stick-hold tracing is disabled in ordinary release sessions.
    wchar_t trace_setting[2]{};
    flick_probe_enabled=GetEnvironmentVariableW(L"NCG_FLICK_DIAGNOSTICS",trace_setting,2)==1 &&
        trace_setting[0]==L'1';
    if(flick_probe_enabled)gyro4all::log("Flick Stick diagnostic tracing enabled.");
    gyro4all::log("Camera integration available. Motion waits for the settings and gameplay gates.");
    gyro4all::log(ncg::camera_axes::available()?"Flick Stick: verified native LookInputController and on-foot CameraControl camera-axis masks available.":"Flick Stick unavailable: no verified native look-axis hook for this executable. Normal controls remain.");
}
void stop_backend(ncg::SensorBackend backend){
    if(backend==ncg::SensorBackend::Direct) sensor_stop();
    else if(backend==ncg::SensorBackend::Sdl) sdl_stop();
}
void update_backend(bool enabled){
    uint8_t slot=0;
    const auto choice=ncg_backend(&slot);
    slot=ncg::effective_sdl_slot(choice,slot);
    const bool deck=ncg_deck_hid();
    const auto current=sensor_backend.current();
    const auto direct=sensor_health(),sdl=sdl_health();
    const bool live=current==ncg::SensorBackend::Direct?(direct==2||direct==3):
        current==ncg::SensorBackend::Sdl?sdl==2:false;
    const auto now=GetTickCount64();
    bool direct_candidate=false;
    // Stay in SDL if nothing is connected instead of repeatedly opening and
    // closing its subsystem. Probe HID device paths infrequently only while
    // Auto fallback is searching, never while a selected SDL pad is live.
    if(enabled&&choice==0&&current==ncg::SensorBackend::Sdl&&!live&&now>=next_direct_probe){
        direct_candidate=sensor_present_hint();next_direct_probe=now+5000;
    }
    auto d=sensor_backend.update(enabled,choice,slot,now,live,direct_candidate,deck);
    if(d.restart){
        reset_optional();ncg_turn(false);
        // Full stop/detach before start. The SDL subsystem is driven only by
        // this game thread; the existing HID worker is joined before SDL starts.
        stop_backend(d.previous);
        last_sensor=255;
        next_direct_probe=now+5000;
        if(d.current==ncg::SensorBackend::Direct){
            gyro4all::log("Gyro backend: direct DualSense HID.");
            sensor_start();
        }else if(d.current==ncg::SensorBackend::Sdl){
            gyro4all::log("Gyro backend: SDL3 (slot %u; zero is automatic).",unsigned(slot));
            sdl_start(slot,choice==2,deck);
        }
    }
    if(d.current==ncg::SensorBackend::Sdl)sdl_poll();
    const auto status=d.current==ncg::SensorBackend::Direct?sensor_health():
        d.current==ncg::SensorBackend::Sdl?sdl_health():0;
    if(status!=last_sensor){
        static const char* hid[]={"idle","searching for DualSense/Edge","full USB sensor reports","full Bluetooth sensor reports","controller opened but no full sensor reports"};
        static const char* sd[]={"idle","searching for sensor-capable gamepad","active gyro and accelerometer","SDL runtime unavailable"};
        gyro4all::log("Sensor: %s",d.current==ncg::SensorBackend::Sdl?(status<4?sd[status]:"unavailable"):(status<5?hid[status]:"unavailable"));
        last_sensor=status;
    }
}
void block(){
    reset_optional();
    ncg_turn(false);
    if(active) {gyro4all::red::reset_scene();active=false;}
    last_view=0; last_camera=0;
}
}
void port_flick_install(){(void)ncg::camera_axes::install();}
void port_inputs_stop(){
    reset_optional();ncg_turn(false);
    stop_backend(sensor_backend.current());sensor_backend.reset();next_direct_probe=0;
    last_sensor=255;
}
void port_flick_state(bool allowed,bool aiming,bool on_foot){
    const auto activation=ncg_activation();
    if(!on_foot || !ncg::gate(activation&0xf,allowed,aiming,on_foot,activation>>4))
        ncg::camera_axes::set_suppressed(false);
}
void port_update(bool allowed,bool aiming,bool on_foot){
    if(!initialized)init();
    if(!recognized){reset_optional();return;}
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
    update_backend(m!=0);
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
    if(!ncg::camera_ok(f)){reset_optional();ncg_turn(false);last_view=0;return;}
    const auto camera=gyro4all::red::camera_identity();
    if(!camera){reset_optional();ncg_turn(false);return;}
    if(last_view!=f.view_id || last_camera!=camera || last_foot!=on_foot || last_aim!=aiming){
        // Preserve the original gyro reset condition, and rearm optional input on aim transitions.
        if(last_view!=f.view_id || last_camera!=camera || last_foot!=on_foot) ncg_turn(false);
        reset_optional(); last_view=f.view_id;last_camera=camera;last_foot=on_foot;last_aim=aiming;
    }
    float threshold=0.f,duration=0.f;
    const auto requested_button=ncg_recenter_button();
    const auto caps=ncg_input_capabilities();
    const uint8_t button=ncg::recenter_supported(requested_button,caps)?requested_button:0;
    const bool want_flick=ncg_flick_config(&threshold,&duration)&&ncg::flick_supported(caps);
    std::string detail;
    const bool valid_foot=on_foot && (want_flick||button) && ncg_status()!=1 &&
        e.recenter_support(detail)==gyro4all::Engine::Recenter::Yes;
    if(button!=last_recenter_button){
        recenter_edge.reset();ncg_touch_recenter(false);smooth_recenter.cancel();recenter_time={};
        last_recenter_button=button;recenter_controller=0;
    }
    uint32_t buttons=0;
    const bool double_tap=button==8;
    const bool physical_button=button>0&&button<=7;
    // Fresh identity is shared by contact and physical buttons, even on
    // a device without a mapped right stick. Never finish a recenter
    // on a different pad after a disconnect or backend handoff.
    const auto button_id=valid_foot&&button ? ncg_buttons(&buttons) : 0;
    if(smooth_recenter.active()&&button_id!=recenter_controller){
        smooth_recenter.cancel();recenter_time={};recenter_controller=0;
    }
    const bool tap_recenter=ncg_touch_recenter(valid_foot&&double_tap&&button_id!=0);
    const bool button_recenter=recenter_edge.update(physical_button && (buttons&(1u<<(button-1))),
        valid_foot&&physical_button&&button_id!=0,button_id);
    if(tap_recenter || button_recenter){
        // Discard motion from before the deliberate press/release and begin
        // a smooth pitch-only transition. Horizontal gyro and flick still work.
        ncg_turn(false);
        smooth_recenter.start();recenter_time={};recenter_controller=button_id;
        gyro4all::log(tap_recenter?"Camera smooth recenter started by touchpad double-tap.":"Camera smooth recenter started.");
    }
    float flick_yaw=0.f,x=0.f,y=0.f;
    const auto stick_id=valid_foot&&want_flick&&ncg::camera_axes::available()
        ? ncg_right_stick(&x,&y) : 0;
    const bool flick_owns_stick=ncg::flick_owns(want_flick,gate==4,on_foot,valid_foot,stick_id!=0,
        ncg::camera_axes::available(),ncg_status()==1);
    if(!flick_owns_stick) reset_flick();
    else {
        if(!flick_was_ready || stick_id!=last_stick_id || threshold!=last_threshold || duration!=last_duration){
            reset_flick();last_stick_id=stick_id;last_threshold=threshold;last_duration=duration;
            flick_was_ready=true;
            gyro4all::log("Flick Stick: native CameraX/Y masked while on foot.");
        }
        const auto now_time=std::chrono::steady_clock::now();
        const float dt=flick_time.time_since_epoch().count()?std::chrono::duration<float>(now_time-flick_time).count():0.f;
        flick_time=now_time;
        if(!std::isfinite(dt)||dt>.1f){
            // A stalled camera update must not hold the native stick disabled.
            reset_flick();
        }else {
            ncg::camera_axes::set_suppressed(true);
            if(ncg::camera_axes::available()) flick_yaw=flick.update(x,y,dt,threshold,duration,true);
            else reset_flick();
        }
        if(flick_yaw&&!turn_logged){gyro4all::log("Flick Stick: first native flick/sweep angle.");turn_logged=true;}
    }
    auto turn=ncg_turn(true);
    if(smooth_recenter.active()){
        const auto now_time=std::chrono::steady_clock::now();
        const float dt=recenter_time.time_since_epoch().count()?std::chrono::duration<float>(now_time-recenter_time).count():0.f;
        recenter_time=now_time;
        float stick_x=0.f,stick_y=0.f;
        const auto physical_id=ncg_right_stick(&stick_x,&stick_y);
        // Compare angular velocity rather than a per-frame displacement so
        // small noise is rejected equally at every frame rate. A conventional
        // right-stick vertical input takes priority when flick isn't owning it.
        const bool manual_pitch=(dt>0.f&&std::abs(turn.up)>.4f*dt) ||
            (!flick_owns_stick&&physical_id!=0&&std::abs(stick_y)>.25f);
        const auto fraction=smooth_recenter.update(dt,valid_foot&&button!=0&&
            button_id!=0&&button_id==recenter_controller,manual_pitch);
        if(fraction){
            if(*fraction==0. || e.recenter(*fraction)){
                // Ignore only low-amplitude pitch while easing; yaw remains native.
                turn.up=0.f;
                if(*fraction==1.) gyro4all::log("Camera smooth recenter complete; yaw unchanged.");
            } else smooth_recenter.cancel();
        }
    }
    // Observe only an intentional, substantial right-stick hold in the validated
    // gameplay view. Own writes are read back immediately; movement between ticks
    // is measured separately. Not a substitute for a camera input hook.
    const bool probe_active=flick_probe_enabled&&flick_was_ready&&stick_id!=0&&std::hypot(x,y)>.3f&&!smooth_recenter.active();
    double probe_pitch=0.,probe_yaw=0.;
    bool probe_ok=false;
    if(probe_active){
        if(!flick_probe.at)flick_probe.begin(now);
        probe_ok=gyro4all::red::diagnostic_angles(probe_pitch,probe_yaw);
        flick_probe.before(x,y,flick_owns_stick,probe_pitch,probe_yaw,probe_ok);
    }else if(flick_probe.at)flick_probe.finish(now,"release");
    const auto applied=ncg::apply(e,f,turn,flick_yaw,ncg_ads_gain(aiming));
    if(probe_active){
        double p=0.,y_after=0.;
        const bool after_ok=gyro4all::red::diagnostic_angles(p,y_after);
        flick_probe.after(probe_pitch,probe_yaw,probe_ok,p,y_after,after_ok);
        if(now-flick_probe.at>=500)flick_probe.finish(now,"hold");
    }
    if(applied && !last_write) {
        gyro4all::log("First controller motion applied to native camera.");
        last_write=true;
    }
}
void port_close(){
    reset_optional();
    ncg::camera_axes::close();
    port_inputs_stop();
    if(adapter) gyro4all::red::close();
    ncg_close(); gyro4all::log_close();
    initialized=recognized=active=adapter=flick_probe_enabled=false;last_view=0; last_camera=0; last_activation=last_sensor=255;last_gate=-1;last_gate_log=0;last_write=false;
}