// SPDX-License-Identifier: GPL-3.0-or-later
#include "sdl_sensor.cpp"
#include <iostream>
static uint64_t rust_id=0;
static unsigned reports=0,detaches=0;
static float last_x=0;
static uint64_t last_age=0;
static unsigned controls=0;
static Controls last_controls{};
extern "C" void ncg_sdl_controls(uint64_t id,uint64_t age,float x,float y,uint32_t b,uint32_t cap,
                                  uint8_t kind,uint8_t contact,float tx,float ty) {
    if(id!=rust_id || age>max_event_age)std::abort();
    last_controls={x,y,b,cap,{kind,contact,tx,ty}};
    ++controls;
}
extern "C" bool ncg_sdl_attach(uint64_t id){if(rust_id && rust_id!=id)return false;rust_id=id;return true;}
extern "C" bool ncg_sdl_report(uint64_t id,uint64_t,uint64_t age,const float* g,const float* a,bool touched){
    if(id!=rust_id || std::abs(g[0])>200.f)return false;
    if(a[1]==9.81f && !touched){++reports;last_x=g[0];last_age=age;}
    return true;
}
extern "C" void ncg_sdl_detach(uint64_t id){if(rust_id==id){rust_id=0;++detaches;}}
static bool SDLCALL enable_fixture(void*,bool){return true;}
int main(){
    // Don't discover or modify real controllers inside the isolated test.
    // Instead use the official virtual joystick API with SDL's hardware
    // backends disabled only in this process's private SDL instance.
    if(!api.load())return 1;
    auto gethint=reinterpret_cast<decltype(&::SDL_GetHint)>(GetProcAddress(api.module,"SDL_GetHint"));
    if(!gethint)return 30;
    auto is=[&](const char* key,const char* value){const auto x=gethint(key);return x&&std::strcmp(x,value)==0;};
    configure_driver_hints(false,false);
    if(!is(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK,"0")||!is(SDL_HINT_JOYSTICK_HIDAPI_PS5,"0"))return 31;
    configure_driver_hints(false,true); // never Deck in Auto
    if(!is(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK,"0"))return 32;
    configure_driver_hints(true,false);
    if(!is(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK,"0")||!is(SDL_HINT_JOYSTICK_HIDAPI_PS5,"1"))return 33;
    configure_driver_hints(true,true);
    if(!is(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK,"1"))return 34;
    configure_driver_hints(false,false); // physical drivers disabled before any initialization

    api.SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI,"0",SDL_HINT_OVERRIDE);
    api.SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_RAWINPUT,"0",SDL_HINT_OVERRIDE);
    api.SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_DIRECTINPUT,"0",SDL_HINT_OVERRIDE);
    api.SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_GAMEINPUT,"0",SDL_HINT_OVERRIDE);
    api.SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_WGI,"0",SDL_HINT_OVERRIDE);
    api.SDL_SetHintWithPriority(SDL_HINT_XINPUT_ENABLED,"0",SDL_HINT_OVERRIDE);
    if(!api.SDL_InitSubSystem(SDL_INIT_GAMEPAD))return 2;
    started=true;health=1;
    api.SDL_SetGamepadEventsEnabled(true);
#define GET(name) auto name=reinterpret_cast<decltype(&::name)>(GetProcAddress(api.module,#name));if(!name)return 3
    GET(SDL_AttachVirtualJoystick);GET(SDL_DetachVirtualJoystick);GET(SDL_GetGamepadJoystick);
    GET(SDL_SendJoystickVirtualSensorData);
    GET(SDL_SetJoystickVirtualAxis);GET(SDL_SetJoystickVirtualButton);GET(SDL_SetJoystickVirtualTouchpad);
#undef GET
    SDL_VirtualJoystickSensorDesc sensors[]={{SDL_SENSOR_ACCEL,250.f},{SDL_SENSOR_GYRO,250.f}};
    SDL_VirtualJoystickDesc desc;SDL_INIT_INTERFACE(&desc);
    desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;desc.naxes=SDL_GAMEPAD_AXIS_COUNT;desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask=(1u<<SDL_GAMEPAD_AXIS_COUNT)-1u;
    desc.button_mask=(1u<<SDL_GAMEPAD_BUTTON_COUNT)-1u;
    desc.nsensors=2;desc.sensors=sensors;desc.name="Fixture motion pad";
    desc.SetSensorsEnabled=enable_fixture;
    // An XInput-like virtual duplicate lacks sensors and must not be eligible.
    auto duplicate_desc=desc;duplicate_desc.nsensors=0;duplicate_desc.sensors=nullptr;
    duplicate_desc.SetSensorsEnabled=nullptr;duplicate_desc.name="Non-sensor fixture";
    auto duplicate=SDL_AttachVirtualJoystick(&duplicate_desc);if(!duplicate)return 22;
    SDL_VirtualJoystickTouchpadDesc touchpads[]={{2}};
    desc.ntouchpads=1;desc.touchpads=touchpads;
    auto id=SDL_AttachVirtualJoystick(&desc);
    if(!id)return 4;
    auto another=SDL_AttachVirtualJoystick(&desc);
    if(!another || another<=id)return 13;
    sdl_poll();
    if(!pad || pad_id!=id)return 5;
    auto j=SDL_GetGamepadJoystick(pad);if(!j)return 6;
    float a[]={0,9.81f,0},g[]={.5f,0,0};
    if(!SDL_SetJoystickVirtualAxis(j,SDL_GAMEPAD_AXIS_RIGHTX,32767)||
       !SDL_SetJoystickVirtualAxis(j,SDL_GAMEPAD_AXIS_RIGHTY,-32768)||
       !SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_LEFT_STICK,true)||
       !SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_DPAD_RIGHT,true))return 23;
    for(uint64_t t=100000000;t<130000000;t+=4000000) {
        if(!SDL_SendJoystickVirtualSensorData(j,SDL_SENSOR_ACCEL,t,a,3) ||
           !SDL_SendJoystickVirtualSensorData(j,SDL_SENSOR_GYRO,t,g,3))return 7;
        sdl_poll();
    }
    if(!reports || last_x!=.5f || sdl_health()!=2 || rust_id!=id)return 8;
    if(!controls||last_controls.x!=1.f||last_controls.y!=1.f||
       (last_controls.capabilities&0x1ff)!=0x1ff||
       last_controls.buttons!=((1u<<0)|(1u<<4))||last_controls.touch.kind!=1)return 24;
    uint64_t t=140000000;
    auto tick=[&]() {
        t+=4000000;
        if(!SDL_SendJoystickVirtualSensorData(j,SDL_SENSOR_ACCEL,t,a,3) ||
           !SDL_SendJoystickVirtualSensorData(j,SDL_SENSOR_GYRO,t,g,3))return false;
        sdl_poll();return true;
    };
    if(!SDL_SetJoystickVirtualAxis(j,SDL_GAMEPAD_AXIS_RIGHTX,-32768)||
       !SDL_SetJoystickVirtualAxis(j,SDL_GAMEPAD_AXIS_RIGHTY,32767)||
       !SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_LEFT_STICK,false)||
       !SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_DPAD_RIGHT,false)||
       !SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_RIGHT_STICK,true)||
       !SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_DPAD_UP,true)||
       !SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_DPAD_DOWN,true)||
       !SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_DPAD_LEFT,true)||!tick())return 25;
    if(last_controls.x!=-1.f||last_controls.y!=-1.f||
       last_controls.buttons!=((1u<<1)|(1u<<3)|(1u<<5)|(1u<<6)))return 26;
    if(!SDL_SetJoystickVirtualTouchpad(j,0,0,true,.25f,.75f,.4f)||!tick())return 27;
    if(last_controls.touch.kind!=2||last_controls.touch.id!=1||
       last_controls.touch.x!=.25f||last_controls.touch.y!=.75f)return 28;
    if(!SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_TOUCHPAD,true)||!tick()||
       last_controls.touch.kind!=3||!(last_controls.buttons&(1u<<2)))return 29;
    if(!SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_TOUCHPAD,false)||
       !SDL_SetJoystickVirtualTouchpad(j,0,1,true,.4f,.6f,.3f)||!tick()||
       last_controls.touch.kind!=3)return 35;
    if(!SDL_SetJoystickVirtualTouchpad(j,0,1,false,.4f,.6f,0.f)||
       !SDL_SetJoystickVirtualTouchpad(j,0,0,false,.25f,.75f,0.f)||!tick()||
       last_controls.touch.kind!=1)return 36;
    // A mapped click with no physical contacts is an invalid gesture but
    // should not pause the existing gyro motion.
    const auto click_reports=reports;
    if(!SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_TOUCHPAD,true)||!tick()||
       last_controls.touch.kind!=3||reports<=click_reports)return 46;
    if(!SDL_SetJoystickVirtualButton(j,SDL_GAMEPAD_BUTTON_TOUCHPAD,false)||!tick()||
       last_controls.touch.kind!=1)return 47;
    const auto before_invalid=controls;
    g[0]=201.f;
    if(!tick()||controls!=before_invalid||rust_id||sdl_health()!=1)return 51;
    g[0]=.5f;
    if(!tick()||rust_id!=id||controls<=before_invalid||sdl_health()!=2)return 52;
    const auto old_controls=controls;
    submit_controls(last_report_at+max_event_age+1);
    if(controls!=old_controls)return 37;
    // Stale and duplicate sensor timestamps cannot recreate controls after
    // a timeout while the same selected physical instance is still present.
    const auto highwater=last_gyro_timestamp;
    detach_motion();
    SDL_GamepadSensorEvent repeat{};repeat.type=SDL_EVENT_GAMEPAD_SENSOR_UPDATE;repeat.which=id;
    repeat.sensor_timestamp=highwater;repeat.timestamp=api.SDL_GetTicksNS();
    repeat.sensor=SDL_SENSOR_ACCEL;repeat.data[1]=9.81f;on_sensor(repeat,repeat.timestamp);
    repeat.sensor=SDL_SENSOR_GYRO;repeat.data[0]=.5f;on_sensor(repeat,repeat.timestamp);
    submit_controls(repeat.timestamp);
    if(rust_id||controls!=old_controls||last_gyro_timestamp!=highwater)return 48;
    if(!tick()||rust_id!=id||controls<=old_controls)return 49;
    // Missing accel match, another controller, or stale host event is dropped.
    const auto before=reports;
    SDL_GamepadSensorEvent event{};event.type=SDL_EVENT_GAMEPAD_SENSOR_UPDATE;
    event.which=id;event.sensor=SDL_SENSOR_GYRO;event.sensor_timestamp=9'000'000'000ull;
    event.timestamp=api.SDL_GetTicksNS();event.data[0]=1;
    on_sensor(event,event.timestamp);
    if(reports!=before)return 9;
    if(!SDL_DetachVirtualJoystick(id))return 10;
    sdl_poll();
    // The second pad is selected only after the active device leaves.
    if(rust_id || !detaches || sdl_health()!=1 || (pad && pad_id!=another))return 11;
    sdl_poll();if(!pad || pad_id!=another)return 14;
    if(!SDL_DetachVirtualJoystick(another))return 15;
    sdl_poll();if(rust_id || pad)return 16;
    // The explicit sorted slot selects the second of two eligible pads.
    auto a_id=SDL_AttachVirtualJoystick(&desc),b_id=SDL_AttachVirtualJoystick(&desc);
    if(!a_id || b_id<=a_id)return 17;
    requested_slot=2;retry_at=0;
    sdl_poll();if(!pad || pad_id!=b_id)return 18;
    if(!SDL_DetachVirtualJoystick(b_id))return 19;
    sdl_poll();if(pad)return 20; // explicit slot unavailable: do not silently choose first
    if(!SDL_DetachVirtualJoystick(a_id))return 21;
    if(!SDL_DetachVirtualJoystick(duplicate))return 38;
    // A pad with nominal sensor capability but no paired reports must yield
    // in Auto, preserving deterministic order and not affecting explicit slot.
    desc.ntouchpads=0;desc.touchpads=nullptr;
    auto quiet=SDL_AttachVirtualJoystick(&desc),healthy=SDL_AttachVirtualJoystick(&desc);
    if(!quiet||healthy<=quiet)return 39;
    requested_slot=0;retry_at=0;sdl_poll();
    if(!pad||pad_id!=quiet)return 40;
    const auto deadline=selected_at+auto_probe_timeout+1;
    failover_if_starved(deadline);
    if(pad)return 41;
    choose_pad(deadline);
    if(!pad||pad_id!=healthy)return 42;
    j=SDL_GetGamepadJoystick(pad);if(!j||!tick())return 43;
    if(last_controls.touch.kind!=0||(last_controls.capabilities&(1u<<7)))return 44;
    // The automatic quarantine must never override deliberate slot selection.
    release_pad();requested_slot=1;retry_at=0;
    choose_pad(deadline+1);
    if(!pad||pad_id!=quiet)return 50;
    if(!SDL_DetachVirtualJoystick(healthy)||!SDL_DetachVirtualJoystick(quiet))return 45;
    sdl_stop();
    if(sdl_health() || started || api.module)return 12;
    std::cout<<"Official private SDL runtime, virtual sensor data, detach and cleanup passed ("<<reports<<" matched samples)\n";
}
