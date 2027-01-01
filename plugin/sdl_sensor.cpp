// SPDX-License-Identifier: GPL-3.0-or-later
// SDL motion uses its own explicitly loaded companion runtime. Do not link to
// or pump the game's SDL instance, synthesize another pad, or modify global input.
#include "sdl_sensor.hpp"
#include <windows.h>
#include <SDL3/SDL.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <string>
#include <limits>
#include <cstring>
#ifndef NCG_SDL_FIXTURE
#include "log.hpp"
#else
namespace gyro4all { void log(const char*,...) {} }
#endif
extern "C" bool ncg_sdl_attach(uint64_t id);
extern "C" bool ncg_sdl_report(uint64_t id,uint64_t timestamp_ns,uint64_t age_ns,const float* gyro,const float* acc,bool touched);
extern "C" void ncg_sdl_detach(uint64_t id);
extern "C" void ncg_sdl_controls(uint64_t id,uint64_t age_ns,float x,float y,uint32_t buttons,uint32_t capabilities,
                                  uint8_t touch_kind,uint8_t contact_id,float tx,float ty);

namespace {
constexpr int required_version=SDL_VERSIONNUM(3,4,22);
constexpr uint64_t max_event_age=50'000'000;
constexpr uint64_t max_pair_skew=30'000'000;
constexpr uint64_t retry_ns=500'000'000;
constexpr uint64_t auto_probe_timeout=2'000'000'000;
constexpr uint64_t auto_quarantine=10'000'000'000;
struct Api {
    HMODULE module=nullptr;
#define SDL_API(name) decltype(&::name) name=nullptr
    SDL_API(SDL_GetVersion);
    SDL_API(SDL_SetHintWithPriority);
    SDL_API(SDL_InitSubSystem);
    SDL_API(SDL_QuitSubSystem);
    SDL_API(SDL_GetGamepads);
    SDL_API(SDL_OpenGamepad);
    SDL_API(SDL_CloseGamepad);
    SDL_API(SDL_GamepadConnected);
    SDL_API(SDL_GamepadHasSensor);
    SDL_API(SDL_SetGamepadSensorEnabled);
    SDL_API(SDL_SetGamepadEventsEnabled);
    SDL_API(SDL_UpdateGamepads);
    SDL_API(SDL_PeepEvents);
    SDL_API(SDL_GetTicksNS);
    SDL_API(SDL_GetGamepadType);
    SDL_API(SDL_GetGamepadStringForType);
    SDL_API(SDL_GamepadHasAxis);
    SDL_API(SDL_GetGamepadAxis);
    SDL_API(SDL_GamepadHasButton);
    SDL_API(SDL_GetGamepadButton);
    SDL_API(SDL_GetNumGamepadTouchpads);
    SDL_API(SDL_GetNumGamepadTouchpadFingers);
    SDL_API(SDL_GetGamepadTouchpadFinger);
    SDL_API(SDL_free);
#undef SDL_API
    bool bind() {
#define GET(name) name=reinterpret_cast<decltype(name)>(GetProcAddress(module,#name)); if(!name)return false
        GET(SDL_GetVersion);GET(SDL_SetHintWithPriority);GET(SDL_InitSubSystem);GET(SDL_QuitSubSystem);
        GET(SDL_GetGamepads);GET(SDL_OpenGamepad);GET(SDL_CloseGamepad);GET(SDL_GamepadConnected);
        GET(SDL_GamepadHasSensor);GET(SDL_SetGamepadSensorEnabled);GET(SDL_SetGamepadEventsEnabled);
        GET(SDL_UpdateGamepads);GET(SDL_PeepEvents);GET(SDL_GetTicksNS);GET(SDL_GetGamepadType);
        GET(SDL_GetGamepadStringForType);GET(SDL_GamepadHasAxis);GET(SDL_GetGamepadAxis);
        GET(SDL_GamepadHasButton);GET(SDL_GetGamepadButton);GET(SDL_GetNumGamepadTouchpads);
        GET(SDL_GetNumGamepadTouchpadFingers);GET(SDL_GetGamepadTouchpadFinger);GET(SDL_free);
#undef GET
        return SDL_GetVersion()==required_version;
    }
    bool load() {
        HMODULE self=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&sdl_start),&self))return false;
        wchar_t name[32768]{};
        const auto n=GetModuleFileNameW(self,name,static_cast<DWORD>(std::size(name)));
        if(!n || n>=std::size(name))return false;
        std::wstring path(name,n);
        const auto sep=path.find_last_of(L"\\/");
        if(sep==std::wstring::npos)return false;
        path.resize(sep+1);
        path+=L"NativeCameraGyro.SDL3.dll";
        module=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module)return false;
        if(!bind()) { FreeLibrary(module); *this={}; return false; }
        return true;
    }
    void unload() {
        if(module)FreeLibrary(module);
        *this={};
    }
};
Api api;
bool started=false, rust_attached=false;
unsigned char health=0;
unsigned requested_slot=0; bool explicit_backend=false,deck_enabled=false;
uint64_t batch_latest_gyro=0;
std::array<SDL_Event,1024> batch_events{};
SDL_Gamepad* pad=nullptr;
SDL_JoystickID pad_id=0;
uint64_t retry_at=0,last_report_at=0,last_gyro_timestamp=0,last_report_age=0;
uint64_t selected_at=0,last_coherent=0;
std::vector<std::pair<SDL_JoystickID,uint64_t>> auto_failed;
std::vector<SDL_JoystickID> last_slots;
struct Sample {uint64_t sensor=0, receipt=0;std::array<float,3> v{};};
Sample accel, pending_gyro;
bool valid(const SDL_GamepadSensorEvent& e,uint64_t now) {
    return e.sensor_timestamp!=0 && e.timestamp<=now && now-e.timestamp<=max_event_age &&
        std::all_of(std::begin(e.data),std::end(e.data),[](float x){return std::isfinite(x);});
}
uint64_t gap(uint64_t a,uint64_t b){return a>b?a-b:b-a;}
void detach_motion() {
    if(rust_attached && pad_id)ncg_sdl_detach(pad_id);
    // Preserve the sensor clock high-water mark while this same selected
    // device remains present. Delayed repeats must not revive ownership.
    rust_attached=false;last_report_at=last_report_age=0;accel={};pending_gyro={};
    if(started)health=1;
}
void release_pad() {
    detach_motion();
    if(pad) {
        if(api.SDL_GamepadConnected(pad)) {
            api.SDL_SetGamepadSensorEnabled(pad,SDL_SENSOR_GYRO,false);
            api.SDL_SetGamepadSensorEnabled(pad,SDL_SENSOR_ACCEL,false);
        }
        api.SDL_CloseGamepad(pad);
    }
    pad=nullptr;pad_id=0;retry_at=selected_at=last_coherent=last_gyro_timestamp=0;
}
const char* neutral_name(SDL_Gamepad* p) {
    const char* s=api.SDL_GetGamepadStringForType(api.SDL_GetGamepadType(p));
    return s&&*s?s:"sensor gamepad";
}
struct Contact {
    uint8_t kind=0,id=0;
    float x=0.f,y=0.f;
};
constexpr SDL_GamepadButton mapped_buttons[]{
    SDL_GAMEPAD_BUTTON_LEFT_STICK,SDL_GAMEPAD_BUTTON_RIGHT_STICK,SDL_GAMEPAD_BUTTON_TOUCHPAD,
    SDL_GAMEPAD_BUTTON_DPAD_UP,SDL_GAMEPAD_BUTTON_DPAD_RIGHT,SDL_GAMEPAD_BUTTON_DPAD_DOWN,SDL_GAMEPAD_BUTTON_DPAD_LEFT
};
struct Controls {
    float x=0,y=0; uint32_t buttons=0,capabilities=0; Contact touch{};
};
float norm_axis(Sint16 a) {
    // Signed SDL sticks use asymmetric 16-bit full scale. Preserve both exact
    // endpoints, with no extra deadzone. SDL Y grows down; negate it for NCG.
    return a<0?float(a)/32768.f:float(a)/32767.f;
}
Contact touch_snapshot(bool clicked) {
    Contact contact{};
    const int count=api.SDL_GetNumGamepadTouchpads(pad);
    if(count<=0)return contact; // never manufacture a neutral touch on a non-touch controller
    if(count>8){contact.kind=3;return contact;}
    bool has_fingers=false;
    for(int i=0;i<count;++i) {
        const int fingers=api.SDL_GetNumGamepadTouchpadFingers(pad,i);
        if(fingers<0 || fingers>16){contact.kind=3;return contact;}
        has_fingers|=fingers>0;
        for(int j=0;j<fingers;++j) {
            bool down=false;float x=0,y=0,pressure=0;
            if(!api.SDL_GetGamepadTouchpadFinger(pad,i,j,&down,&x,&y,&pressure)) {
                contact.kind=3;return contact;
            }
            if(!down)continue;
            if(contact.kind==2 || !std::isfinite(x)||!std::isfinite(y) ||
                x<0.f||x>1.f||y<0.f||y>1.f) {
                contact.kind=3;return contact;
            }
            contact={2,static_cast<uint8_t>(1+16*i+j),x,y};
        }
    }
    if(has_fingers && contact.kind==0)contact.kind=1;
    if(clicked && contact.kind)contact.kind=3;
    return contact;
}
Controls controls_snapshot() {
    Controls c{};
    for(unsigned i=0;i<std::size(mapped_buttons);++i) {
        if(!api.SDL_GamepadHasButton(pad,mapped_buttons[i]))continue;
        c.capabilities|=1u<<i;
        if(api.SDL_GetGamepadButton(pad,mapped_buttons[i]))c.buttons|=1u<<i;
    }
    if(api.SDL_GamepadHasAxis(pad,SDL_GAMEPAD_AXIS_RIGHTX) &&
       api.SDL_GamepadHasAxis(pad,SDL_GAMEPAD_AXIS_RIGHTY)) {
        c.capabilities|=1u<<8;
        c.x=norm_axis(api.SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHTX));
        c.y=-norm_axis(api.SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHTY));
    }
    // Only offer double-tap when the controller exposes both mapped contact
    // and mapped physical click (so a press is distinguishable from a tap).
    c.touch=touch_snapshot((c.buttons&(1u<<2))!=0);
    if(c.touch.kind!=0 && (c.capabilities&(1u<<2)))c.capabilities|=1u<<7;
    return c;
}
bool touch_contact() {
    // Only actual contacts pause the gyro. Physical click is considered
    // separately by gesture snapshots, which reject click as a tap.
    const auto t=touch_snapshot(false);
    return t.kind==2 || t.kind==3;
}
void submit_controls(uint64_t now) {
    if(!rust_attached || !pad || !pad_id || !last_report_at ||
        now<last_report_at || now-last_report_at>max_event_age ||
        last_report_age>max_event_age-(now-last_report_at))return;
    // Actual current SDL state exactly once per poll, not reconstructed from
    // delayed motion events. A missed intra-frame tap is not invented.
    const auto c=controls_snapshot();
    ncg_sdl_controls(pad_id,last_report_age+(now-last_report_at),c.x,c.y,c.buttons,c.capabilities,
                     c.touch.kind,c.touch.id,c.touch.x,c.touch.y);
}
void submit(uint64_t now) {
    if(!pending_gyro.sensor || !accel.sensor || pending_gyro.sensor<=last_gyro_timestamp ||
       gap(accel.sensor,pending_gyro.sensor)>max_pair_skew ||
       pending_gyro.receipt>now || now-pending_gyro.receipt>max_event_age ||
       accel.receipt>now || now-accel.receipt>max_event_age)return;
    if(!rust_attached) rust_attached=ncg_sdl_attach(pad_id);
    if(!rust_attached){pending_gyro={};return;}
    const uint64_t device_age=batch_latest_gyro>=pending_gyro.sensor?batch_latest_gyro-pending_gyro.sensor:0;
    const uint64_t receipt_age=now-pending_gyro.receipt;
    const uint64_t estimated_age=std::max(device_age,receipt_age);
    if(estimated_age>max_event_age){pending_gyro={};return;}
    const bool accepted=ncg_sdl_report(pad_id,pending_gyro.sensor,estimated_age,pending_gyro.v.data(),accel.v.data(),touch_contact());
    last_gyro_timestamp=pending_gyro.sensor;pending_gyro={};
    if(accepted){
        last_report_at=now;last_report_age=estimated_age;last_coherent=now;health=2;
    }else{
        // Only a sample actually accepted by the core can make controls fresh.
        // Keep the selected SDL device and its timestamp watermark, but drop
        // its Rust owner and all queued input until a new coherent sample.
        detach_motion();
    }
}
void on_sensor(const SDL_GamepadSensorEvent& e,uint64_t now) {
    if(!pad || e.which!=pad_id || !valid(e,now))return;
    const Sample s={e.sensor_timestamp,e.timestamp,{e.data[0],e.data[1],e.data[2]}};
    if(pending_gyro.sensor && (now<pending_gyro.receipt || now-pending_gyro.receipt>max_event_age))
        pending_gyro={};
    if(e.sensor==SDL_SENSOR_ACCEL) {
        if(accel.sensor && s.sensor<accel.sensor)return;
        accel=s;
    } else if(e.sensor==SDL_SENSOR_GYRO) {
        if(last_gyro_timestamp && s.sensor<last_gyro_timestamp)return;
        if(s.sensor<=last_gyro_timestamp || (pending_gyro.sensor && s.sensor<=pending_gyro.sensor))return;
        pending_gyro=s;
    } else return;
    submit(now);
}
void failover_if_starved(uint64_t now) {
    if(requested_slot || !pad)return;
    const uint64_t start=last_coherent?last_coherent:selected_at;
    if(now<start || now-start<auto_probe_timeout)return;
    gyro4all::log("SDL3: selected automatic pad produced no coherent recent motion; trying another eligible slot.");
    auto_failed.emplace_back(pad_id,now+auto_quarantine);
    release_pad();
}
void choose_pad(uint64_t now) {
    if(pad || now<retry_at)return;
    retry_at=now+retry_ns;
    int n=0;
    SDL_JoystickID* ids=api.SDL_GetGamepads(&n);
    if(!ids)return;
    std::vector<SDL_JoystickID> sorted;
    if(n>0 && n<=256)sorted.assign(ids,ids+n);
    api.SDL_free(ids);
    std::sort(sorted.begin(),sorted.end());
    sorted.erase(std::unique(sorted.begin(),sorted.end()),sorted.end());
    std::vector<std::pair<SDL_JoystickID,SDL_Gamepad*>> eligible;
    for(auto id:sorted) {
        if(!id || eligible.size()>=8)continue;
        auto p=api.SDL_OpenGamepad(id);
        if(!p)continue;
        if(api.SDL_GamepadHasSensor(p,SDL_SENSOR_ACCEL) && api.SDL_GamepadHasSensor(p,SDL_SENSOR_GYRO))
            eligible.emplace_back(id,p);
        else api.SDL_CloseGamepad(p);
    }
    std::vector<SDL_JoystickID> current;
    for(auto [id,p]:eligible)current.push_back(id);
    if(current!=last_slots) {
        if(current.empty())gyro4all::log("SDL3: no mapped controller with both gyro and accelerometer.");
        for(size_t i=0;i<eligible.size();++i)
            gyro4all::log("SDL3 sensor slot %u: %s",unsigned(i+1),neutral_name(eligible[i].second));
        last_slots=std::move(current);
    }
    std::erase_if(auto_failed,[&](const auto& failed) {
        return now>=failed.second || std::find(sorted.begin(),sorted.end(),failed.first)==sorted.end();
    });
    const size_t first=requested_slot?requested_slot-1:0;
    for(size_t i=0;i<eligible.size();++i) {
        auto [id,p]=eligible[i];
        const bool quarantined=!requested_slot && std::any_of(auto_failed.begin(),auto_failed.end(),
            [&](const auto& failed){return failed.first==id;});
        if(!quarantined && !pad && i>=first && (!requested_slot||i==first)) {
            const bool a=api.SDL_SetGamepadSensorEnabled(p,SDL_SENSOR_ACCEL,true);
            const bool g=a&&api.SDL_SetGamepadSensorEnabled(p,SDL_SENSOR_GYRO,true);
            if(a&&g) {
                pad=p;pad_id=id;selected_at=now;last_coherent=0;
                gyro4all::log("SDL3 selected sensor slot %u: %s",unsigned(i+1),neutral_name(p));
                continue;
            }
            if(a)api.SDL_SetGamepadSensorEnabled(p,SDL_SENSOR_ACCEL,false);
        }
        api.SDL_CloseGamepad(p);
    }
}
void configure_driver_hints(bool explicit_sdl,bool experimental_deck){
    experimental_deck=explicit_sdl&&experimental_deck;
    // Only private SDL state: no system/controller profile changes.
    auto hint=[](const char* key,const char* val){return api.SDL_SetHintWithPriority(key,val,SDL_HINT_OVERRIDE);};
    // Avoid Windows raw input recipient registration conflicts with the game.
    hint(SDL_HINT_JOYSTICK_RAWINPUT,"0");
    hint(SDL_HINT_JOYSTICK_GAMEINPUT_RAW,"0");
    // Auto keeps the direct DualSense path separate; PS5 via SDL is an
    // explicit choice if the direct reader cannot access its full report.
    hint(SDL_HINT_JOYSTICK_HIDAPI_PS5,explicit_sdl?"1":"0");
    hint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    // SDL's Deck driver temporarily disables lizard mappings and feeds a
    // hardware watchdog. It is opt-in only, never accessed during Auto.
    hint(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK,experimental_deck?"1":"0");
    // Do not opt into Steam Controller lizard-mode changes automatically.
    hint(SDL_HINT_JOYSTICK_HIDAPI_STEAM,"0");
    if(experimental_deck)gyro4all::log("SDL3: experimental Deck HID explicitly enabled; SDL driver may temporarily alter trackpad/lizard-mode behavior.");
    hint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS,"auto");
    hint(SDL_HINT_JOYSTICK_HIDAPI_PS5_PLAYER_LED,"0");
    hint(SDL_HINT_JOYSTICK_HIDAPI_SWITCH_PLAYER_LED,"0");
}
}
void sdl_start(unsigned slot,bool explicit_sdl,bool experimental_deck) {
    experimental_deck=explicit_sdl&&experimental_deck;
    slot=std::min(slot,8u);
    if(started && requested_slot==slot && explicit_backend==explicit_sdl&&deck_enabled==experimental_deck)return;
    sdl_stop();requested_slot=slot;explicit_backend=explicit_sdl;deck_enabled=experimental_deck;
    if(!api.load()){health=3;gyro4all::log("SDL3 companion missing, incompatible, or unavailable.");return;}
    configure_driver_hints(explicit_sdl,experimental_deck);
    if(!api.SDL_InitSubSystem(SDL_INIT_GAMEPAD)){
        api.unload();health=3;gyro4all::log("SDL3 gamepad initialization failed.");return;
    }
    started=true;health=1;
    api.SDL_SetGamepadEventsEnabled(true);
    gyro4all::log("SDL3 private motion runtime ready (version 3.4.22).");
}
void sdl_poll() {
    if(!started)return;
    // SDL_UpdateGamepads updates its private joystick state. Never call
    // SDL_PumpEvents/PollEvent (which may process Win32 game window messages).
    api.SDL_UpdateGamepads();
    auto now=api.SDL_GetTicksNS();
    if(pad && !api.SDL_GamepadConnected(pad))release_pad();
    choose_pad(now);
    int total=0;
    while(total<int(batch_events.size())){
        const int n=api.SDL_PeepEvents(batch_events.data()+total,
            std::min(64,int(batch_events.size())-total),SDL_GETEVENT,SDL_EVENT_FIRST,SDL_EVENT_LAST);
        if(n<=0)break;
        total+=n;
    }
    now=api.SDL_GetTicksNS();
    batch_latest_gyro=0;
    for(int i=0;i<total;++i){
        const auto& e=batch_events[i];
        if(e.type==SDL_EVENT_GAMEPAD_SENSOR_UPDATE&&e.gsensor.which==pad_id&&e.gsensor.sensor==SDL_SENSOR_GYRO&&valid(e.gsensor,now))
            batch_latest_gyro=std::max(batch_latest_gyro,e.gsensor.sensor_timestamp);
    }
    for(int i=0;i<total;++i){
        const auto& e=batch_events[i];
        if(e.type==SDL_EVENT_GAMEPAD_SENSOR_UPDATE)on_sensor(e.gsensor,now);
        else if(e.type==SDL_EVENT_GAMEPAD_REMOVED && e.gdevice.which==pad_id)release_pad();
    }
    batch_latest_gyro=0;
    if(rust_attached && (now<last_report_at || now-last_report_at>max_event_age ||
        last_report_age>max_event_age-(now-last_report_at)))detach_motion();
    submit_controls(now);
    failover_if_starved(now);
}
void sdl_stop() {
    if(started){
        release_pad();
        api.SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        started=false;
    }
    api.unload();last_slots.clear();auto_failed.clear();retry_at=0;health=0;
}
unsigned char sdl_health(){return health;}
