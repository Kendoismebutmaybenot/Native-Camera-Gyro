// SPDX-License-Identifier: GPL-3.0-only
//! Narrow in-process adapter: no filesystem, process or controller output API. Angles are radians.
mod gyro;
mod gyro_math;
mod gyro_report;
mod touch_tap;
mod sdl_report;
mod sdl_controls;
use std::sync::{LazyLock,Mutex};
use std::time::{Duration,Instant};
use std::sync::atomic::{AtomicBool,Ordering};
use gyro::{PadConnection,Settings};
use gyro_report::{Calibration,Latest,Raw};
#[derive(Default)]
struct Source {
    id: u64, sdl: bool, sdl_input_ready: bool, sdl_latest: sdl_report::SdlLatest, sdl_controls: sdl_controls::SdlControls, latest: Latest, calibration: Calibration,
    tap: touch_tap::DoubleTap, touch_gate: Option<Instant>, touch_opened: Option<Instant>,
    tap_pending: Option<Instant>,
}
const TOUCH_GATE_AGE: Duration = Duration::from_millis(100);
const TOUCH_REPORT_AGE: Duration = Duration::from_millis(50);
static TOUCH_ACTIVE: AtomicBool = AtomicBool::new(false);
impl Source {
    fn reset_touch(&mut self) {
        self.tap.reset();
        self.touch_gate=None; self.touch_opened=None; self.tap_pending=None;
    }
    fn touch_sample(&self,now:Instant)->Option<(Instant,touch_tap::Touch)> {
        if self.sdl {self.sdl_controls.touch(now)}else{self.latest.touch(now)}
    }
    fn touch_update(&mut self,now:Instant) {
        if self.touch_gate.is_none_or(|at|now.saturating_duration_since(at)>TOUCH_GATE_AGE) {
            self.reset_touch();return;
        }
        let Some((at,contact))=self.touch_sample(now) else {
            self.tap.reset();self.tap_pending=None;return;
        };
        if self.touch_opened.is_none_or(|start|at<start) || now.saturating_duration_since(at)>TOUCH_REPORT_AGE {
            self.tap.reset();self.tap_pending=None;return;
        }
        if contact==touch_tap::Touch::Invalid { self.tap_pending=None; }
        if self.tap.update(at,contact) { self.tap_pending=Some(at); }
    }
    fn touch_tick(&mut self,now:Instant,allow:bool)->bool {
        if !allow || self.id==0 || self.touch_sample(now).is_none_or(|(at,_)|now.saturating_duration_since(at)>TOUCH_REPORT_AGE) {
            self.reset_touch();return false;
        }
        if self.touch_gate.is_none_or(|at|now.saturating_duration_since(at)>TOUCH_GATE_AGE) {
            self.reset_touch();self.touch_opened=Some(now);
        }
        self.touch_gate=Some(now);
        let neutral=matches!(self.touch_sample(now),Some((_,touch_tap::Touch::Neutral)));
        self.tap_pending.take().is_some_and(|at|neutral&&self.touch_opened.is_some_and(|start|at>=start)&&now.saturating_duration_since(at)<=TOUCH_REPORT_AGE)
    }
}
static SOURCE: LazyLock<Mutex<Source>>=LazyLock::new(||Mutex::new(Source::default()));
fn source()->std::sync::MutexGuard<'static,Source> { SOURCE.lock().unwrap_or_else(|e|e.into_inner()) }

#[unsafe(no_mangle)]
pub extern "C" fn ncg_mode()->u8 { gyro::mode() }
#[unsafe(no_mangle)]
pub extern "C" fn ncg_activation()->u8 { gyro::activation() }
#[unsafe(no_mangle)]
pub extern "C" fn ncg_enabled()->bool { gyro::mode()!=0 }
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_flick_config(threshold:*mut f32,duration:*mut f32)->bool {
    if threshold.is_null() || duration.is_null() {return false}
    let cfg=gyro::settings();
    unsafe { *threshold=cfg.flick_threshold; *duration=cfg.flick_duration; }
    cfg.mode!=0 && cfg.flick
}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_ads_gain(aiming:bool)->f32 {
    if aiming { gyro::settings().ads_multiplier } else { 1. }
}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_recenter_button()->u8 {
    let cfg=gyro::settings();
    if cfg.mode==0 {0} else {cfg.recenter_button}
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_backend(slot:*mut u8)->u8 {
    let cfg=gyro::settings();
    if !slot.is_null(){unsafe{*slot=cfg.sdl_slot;}}
    cfg.backend
}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_deck_hid()->bool { let cfg=gyro::settings();cfg.backend==2&&cfg.steam_deck_hid }
#[unsafe(no_mangle)]
pub extern "C" fn ncg_status()->u8 { gyro::calibration_status() }
#[unsafe(no_mangle)]
pub extern "C" fn ncg_calibrate(){ncg_touch_recenter(false);gyro::request_calibration();}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_config(data:*const u8,n:usize) {
    if data.is_null() || n>16384{return}
    let bytes=unsafe{std::slice::from_raw_parts(data,n)};
    let Ok(text)=std::str::from_utf8(bytes) else {return};
    let mut cfg=gyro::parse_settings(text);
    let old=gyro::settings();
    if old.recenter_button!=cfg.recenter_button || old.mode!=cfg.mode || old.custom_mask!=cfg.custom_mask { ncg_touch_recenter(false); }
    cfg.calibration_request=old.calibration_request;
    gyro::set_settings(cfg);
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_attach(id:u64,feature:*const u8,n:usize){
    if id==0 || n>256 || gyro::settings().backend==2{return}
    let b=if feature.is_null(){&[][..]}else{unsafe{std::slice::from_raw_parts(feature,n)}};
    let mut s=source();
    // A transport may never replace a live owner. Explicit detach first.
    if s.sdl {return}
    if s.id!=id {
        *s=Source{id, calibration:Calibration::from_feature(b), ..Source::default()};
        gyro::poll(&gyro::settings(), Some(PadConnection::Hid(id)),None,false);
    }
}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_detach(id:u64){
    let mut s=source();
    if !s.sdl && s.id==id {
        *s=Source::default();
        gyro::poll(&gyro::settings(),None,None,false);
        gyro::focus_lost();
    }
}
fn parse_report(raw:&[u8],bt:bool)->Option<Raw>{
    // Sony full reports: bit 7 marks an inactive touch; contact, not click.
    let p=if bt{34}else{33};
    let touched=(*raw.get(p)?&0x80)==0 || (*raw.get(p+4)?&0x80)==0;
    Raw::read(raw,bt,touched)
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_report(id:u64,data:*const u8,n:usize,bt:bool){
    if !ncg_enabled()||id==0||data.is_null()||n>256||gyro::settings().backend==2{return}
    let report=unsafe{std::slice::from_raw_parts(data,n)};
    let now=Instant::now();
    let mut s=source();
    if s.sdl || id!=s.id{return}
    s.latest.update(now,parse_report(report,bt));
    if TOUCH_ACTIVE.load(Ordering::Acquire) { s.touch_update(now); }
    let sample=s.latest.sample(now,&s.calibration);
    gyro::poll(&gyro::settings(),Some(PadConnection::Hid(id)),sample,true);
}
// Generic SDL path is selected explicitly. A physical HID and SDL source may
// advertise the same controller but never share an owner or integrate twice.
#[unsafe(no_mangle)]
pub extern "C" fn ncg_sdl_attach(id:u64)->bool {
    if id==0 || !ncg_enabled() || gyro::settings().backend==1{return false}
    let mut s=source();
    if s.id!=0 {return s.sdl && s.id==id}
    *s=Source{id,sdl:true,..Source::default()};
    TOUCH_ACTIVE.store(false,Ordering::Release);
    gyro::poll(&gyro::settings(),Some(PadConnection::Sdl(id)),None,false);
    true
}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_sdl_detach(id:u64) {
    let mut s=source();
    if !s.sdl || s.id!=id{return}
    *s=Source::default();
    TOUCH_ACTIVE.store(false,Ordering::Release);
    gyro::poll(&gyro::settings(),None,None,false);
    gyro::focus_lost();
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_sdl_report(id:u64,timestamp_ns:u64,age_ns:u64,
    gyro_rad_s:*const f32,acc_m_s2:*const f32,touched:bool)->bool {
    if !ncg_enabled() || id==0 || gyro::settings().backend==1{return false}
    let mut s=source();
    if !s.sdl || s.id!=id{return false}
    let update=if gyro_rad_s.is_null() || acc_m_s2.is_null() || age_ns>50_000_000 {
        sdl_report::Update::Clear
    }else{
        let w=unsafe{[ *gyro_rad_s, *gyro_rad_s.add(1), *gyro_rad_s.add(2) ]};
        let a=unsafe{[ *acc_m_s2, *acc_m_s2.add(1), *acc_m_s2.add(2) ]};
        // Anchor each device timestamp within the event batch instead of
        // collapsing millisecond-spaced sensor readings into one frame.
        let now=Instant::now();
        let received=now.checked_sub(Duration::from_nanos(age_ns)).unwrap_or(now);
        s.sdl_latest.update(received,timestamp_ns,w,a,touched)
    };
    if let sdl_report::Update::Sample(sample)=update {
        s.sdl_input_ready=true;
        gyro::poll(&gyro::settings(),Some(PadConnection::Sdl(id)),Some(sample),true);
        true
    }else{
        // A non-coherent sensor report cannot enable the camera-axis mask
        // or leave a queued recenter. Wait for a genuinely valid sample.
        s.sdl_input_ready=false;
        s.sdl_controls=sdl_controls::SdlControls::default();
        s.reset_touch();
        TOUCH_ACTIVE.store(false,Ordering::Release);
        if matches!(update,sdl_report::Update::Clear){
            gyro::poll(&gyro::settings(),Some(PadConnection::Sdl(id)),None,false);
        }
        false
    }
}
// Read-only SDL input snapshot for the selected gyro controller. Capabilities
// are independently validated; unknown/unavailable input never becomes an edge.
#[unsafe(no_mangle)]
pub extern "C" fn ncg_sdl_controls(id:u64,age_ns:u64,x:f32,y:f32,buttons:u32,
    capabilities:u32,touch_kind:u8,contact_id:u8,tx:f32,ty:f32) {
    if !ncg_enabled() || id==0 || gyro::settings().backend==1{return}
    let now=Instant::now();
    let mut s=source();
    if !s.sdl || s.id!=id || !s.sdl_input_ready{return}
    s.sdl_controls.update(now,age_ns,x,y,buttons,capabilities,touch_kind,contact_id,tx,ty);
    if TOUCH_ACTIVE.load(Ordering::Acquire){s.touch_update(now);}
}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_input_capabilities()->u32 {
    if !ncg_enabled(){return 0}
    let s=source(); let now=Instant::now();
    if s.id==0{return 0}
    if s.sdl{s.sdl_controls.capabilities(now)}
    else if s.latest.buttons(now).is_some(){0x1ff}
    else{0}
}
// Return the selected controller connection ID, zero if no fresh right stick.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_right_stick(x:*mut f32,y:*mut f32)->u64 {
    if x.is_null() || y.is_null() {return 0}
    unsafe{*x=0.;*y=0.;}
    if !ncg_enabled(){return 0}
    let s=source();
    if s.id==0{return 0}
    let now=Instant::now();
    let stick=if s.sdl{s.sdl_controls.stick(now)}else{s.latest.right_stick(now)};
    let Some([rx,ry])=stick else{return 0};
    unsafe{*x=rx;*y=ry;}
    s.id
}
// Return the selected controller connection ID and supported recenter button mask.
// Zero indicates invalid/stale/no selected device; the output is reset.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_buttons(mask:*mut u32)->u64 {
    if mask.is_null(){return 0}
    unsafe{*mask=0;}
    if !ncg_enabled(){return 0}
    let s=source();
    if s.id==0{return 0}
    let now=Instant::now();
    let buttons=if s.sdl{s.sdl_controls.buttons(now)}else{s.latest.buttons(now)};
    let Some(buttons)=buttons else{return 0};
    unsafe{*mask=buttons;}
    s.id
}
// Only the validated native camera tick opens this short heartbeat. Consume
// the gesture exactly once; never retain a tap from a blocked camera or menu.
#[unsafe(no_mangle)]
pub extern "C" fn ncg_touch_recenter(allow:bool)->bool {
    if !allow {
        if TOUCH_ACTIVE.swap(false,Ordering::AcqRel) { source().reset_touch(); }
        return false;
    }
    let now=Instant::now();
    let mut s=source();
    let hit=s.touch_tick(now,true);
    TOUCH_ACTIVE.store(s.touch_gate.is_some(),Ordering::Release);
    hit
}
#[repr(C)]
#[derive(Clone,Copy,Default)]
pub struct Turn {right:f32,up:f32}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_turn(allow:bool)->Turn {
    let [right,up]=gyro::camera(gyro::mode(),allow,1,0);
    Turn{right,up}
}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_close() {
    TOUCH_ACTIVE.store(false,Ordering::Release);
    let mut s=source();
    *s=Source::default();
    gyro::set_settings(Settings::default());
    gyro::focus_lost();
}
#[cfg(test)]
mod abi_tests{
 use super::*;
 use std::{thread,time::Duration};
 #[test] fn sdl_touch_gate_is_one_shot_and_owner_scoped() {
    let epoch=Instant::now();
    let mut s=Source{id:7,sdl:true,..Source::default()};
    let event=|s:&mut Source,ms:u64,kind:u8,gate:bool,caps:u32| {
        let at=epoch+Duration::from_millis(ms);
        s.sdl_controls.update(at,0,0.,0.,0,caps,kind,1,0.5,0.5);
        s.touch_update(at);
        s.touch_tick(at,gate)
    };
    let touch=sdl_controls::CONTACT;
    assert!(!event(&mut s,0,1,true,touch)); // open gate; requires neutral report after
    assert!(!event(&mut s,10,1,true,touch));
    assert!(!event(&mut s,20,2,true,touch));
    assert!(!event(&mut s,50,2,true,touch));
    assert!(!event(&mut s,70,1,true,touch));
    assert!(!event(&mut s,100,2,true,touch));
    assert!(!event(&mut s,130,2,true,touch));
    assert!(!event(&mut s,150,1,true,touch));
    assert!(event(&mut s,160,1,true,touch)); // consume exactly once
    assert!(!event(&mut s,170,2,true,touch));
    assert!(!event(&mut s,200,1,true,touch));
    assert!(!event(&mut s,230,2,false,touch)); // close gate mid gesture
    assert!(!event(&mut s,250,1,true,touch));
    assert!(!event(&mut s,270,1,true,touch));
    assert!(!event(&mut s,290,2,true,touch));
    assert!(!event(&mut s,320,3,true,touch)); // click/multitouch invalid
    assert!(!event(&mut s,345,1,true,touch));
    assert!(!event(&mut s,370,2,true,0)); // unsupported contact
    assert!(!event(&mut s,400,1,true,touch));
    assert!(!s.touch_tick(epoch+Duration::from_millis(460),true)); // stale
    assert_eq!(s.sdl_controls.buttons(epoch+Duration::from_millis(400)),Some(0));
 }
 #[test] fn touch_recenter_reports_are_one_shot_and_gate_scoped() {
    for bt in [false,true] {
        let epoch=Instant::now();
        let base=if bt {2}else{1};
        let make=|ms:u64,contact:bool,click:bool| {
            let mut r=vec![0u8;if bt{78}else{64}];
            r[0]=if bt{0x31}else{1};
            r[base+27..base+31].copy_from_slice(&((ms*3000+12000) as u32).to_le_bytes());
            r[base+32..base+36].copy_from_slice(if contact {&[7,0x34,0x52,0x12]}else{&[128,0,0,0]});
            r[base+36]=128;
            if click {r[base+9]=2}
            r
        };
        let report=|s:&mut Source,ms:u64,contact:bool,click:bool,gate:bool| {
            let at=epoch+Duration::from_millis(ms);
            s.latest.update(at,parse_report(&make(ms,contact,click),bt));
            // Existing gyro touch-pause flag remains exactly physical contact.
            assert_eq!(s.latest.sample(at,&s.calibration).unwrap().3,contact);
            s.touch_update(at);
            s.touch_tick(at,gate)
        };
        let mut s=Source{id:1,..Source::default()};
        assert!(!report(&mut s,0,false,false,true)); // first camera tick arms heartbeat
        assert!(!report(&mut s,10,false,false,true));
        assert!(!report(&mut s,20,true,false,true));
        assert!(!report(&mut s,40,true,false,true));
        assert!(!report(&mut s,60,false,false,true));
        assert!(!report(&mut s,80,false,false,true));
        assert!(!report(&mut s,100,true,false,true));
        assert!(!report(&mut s,120,true,false,true));
        assert!(!report(&mut s,140,false,false,true));
        assert!(report(&mut s,150,false,false,true));
        assert!(!s.touch_tick(epoch+Duration::from_millis(151),true));
        // A context transition invalidates both taps and any queued result.
        assert!(!report(&mut s,160,true,false,true));
        assert!(!report(&mut s,180,false,false,true));
        assert!(!s.touch_tick(epoch+Duration::from_millis(185),false));
        assert!(!report(&mut s,210,true,false,true)); // held at resume
        assert!(!report(&mut s,240,false,false,true));
        assert!(!report(&mut s,270,true,false,true));
        assert!(!report(&mut s,300,false,false,true));
        assert!(!report(&mut s,330,true,true,true)); // physical click invalidates
        assert!(!report(&mut s,360,false,false,true));
        assert!(!report(&mut s,390,true,false,true));
        assert!(!report(&mut s,420,false,false,true));
        assert!(!report(&mut s,510,true,false,true)); // report gap
        assert!(!report(&mut s,530,false,false,true));
        // No gesture may reappear after controller loss.
        s=Source::default();
        assert!(!s.touch_tick(epoch+Duration::from_millis(531),true));
    }
 }
 #[test] fn natural_double_taps_on_all_contact_transports() {
    for transport in [0,1,2] { // USB, Bluetooth and SDL touch snapshots
        let epoch=Instant::now();
        let mut src=Source{id:1,sdl:transport==2,..Source::default()};
        let event=|s:&mut Source,ms:u64,p:Option<(u8,u16,u16)>,click:bool,gate:bool| {
            let at=epoch+Duration::from_millis(ms);
            if transport==2 {
                let (id,x,y)=p.unwrap_or((0,0,0));
                s.sdl_controls.update(at,0,0.,0.,if click {4}else{0},sdl_controls::CONTACT|4,
                    if p.is_some(){2}else{1},id,x as f32/1919.,y as f32/1079.);
            }else{
                let bt=transport==1;
                let base=if bt {2}else{1};
                let mut r=vec![0u8;if bt {78}else{64}];r[0]=if bt {0x31}else{1};
                r[base+27..base+31].copy_from_slice(&((ms*3000+12000) as u32).to_le_bytes());
                let payload=if let Some((id,x,y))=p {
                    [id,x as u8,((x>>8) as u8)|((y as u8)<<4),(y>>4) as u8]
                } else {[128,0,0,0]};
                r[base+32..base+36].copy_from_slice(&payload);
                r[base+36]=128;
                if click {r[base+9]=2;}
                s.latest.update(at,parse_report(&r,bt));
                // Gesture leniency never changes the raw touch-pause state.
                assert_eq!(s.latest.sample(at,&s.calibration).unwrap().3,p.is_some());
            }
            s.touch_update(at);
            s.touch_tick(at,gate)
        };
        let n=None; let a=Some((3,500,400)); let b=Some((6,1400,850));
        let mut hits=0;
        for (ms,p) in [(0,n),(16,n),(32,a),(48,Some((3,550,460))),(64,n),
            (69,Some((4,530,430))),(96,n),(112,n),(164,n),(216,n),(268,n),
            (320,n),(372,b),(424,Some((6,1320,900))),(476,b),(518,n),(535,n),(560,n)] {
            let hit=event(&mut src,ms,p,false,true);
            assert_eq!(hit,ms==535,"transport {transport}, sample {ms}");
            hits+=u32::from(hit);
        }
        assert_eq!(hits,1);
        // The same two taps interrupted before stable release must not fire.
        for (ms,p,click,gate) in [(590,a,false,true),(620,n,false,true),(650,b,false,true),
            (680,n,false,true),(685,n,false,false),(699,n,false,true),(720,n,false,true),
            (740,a,false,true),(760,n,false,true),(790,b,true,true),(820,n,false,true),
            (850,n,false,true)] {
            assert!(!event(&mut src,ms,p,click,gate),"transport {transport}, sample {ms}");
        }
    }
 }
 #[test] fn tested_public_input_output_route() {
    let cfg=b"[controller]\ngyro_activation=always\ngyro_space=local_yaw\ngyro_sensitivity_x=2.0\ngyro_deadzone=0\ngyro_tightening=0";
    ncg_close(); assert!(!ncg_enabled());
    unsafe{ncg_config(cfg.as_ptr(),cfg.len());ncg_attach(12,std::ptr::null(),0)};
    let mut r=[0u8;64]; r[0]=1;r[33]=128;r[37]=128;r[18..20].copy_from_slice(&1440i16.to_le_bytes());r[24..26].copy_from_slice(&8192i16.to_le_bytes());
    for i in 1u32..=10 {
        r[28..32].copy_from_slice(&(i*12000).to_le_bytes());
        unsafe{ncg_report(12,r.as_ptr(),64,false)};
        if i==1 {assert_eq!(ncg_turn(true).right,0.0);}
        thread::sleep(Duration::from_millis(5));
    }
    let turn=ncg_turn(true);
    assert!(turn.right.is_finite() && turn.right.abs()>0.02 && turn.right.abs()<0.2);
    assert!(turn.up.abs()<1e-6);
    assert_eq!(ncg_turn(true).right,0.);
    r[28..32].copy_from_slice(&132000u32.to_le_bytes());r[37]=0;
    unsafe{ncg_report(12,r.as_ptr(),64,false);}
    assert_eq!(ncg_turn(true).right,0.);
    let (mut x,mut y)=(9.,9.);
    r[3]=255;r[4]=0;r[8]=4;r[9]=192;r[10]=2;
    r[28..32].copy_from_slice(&144000u32.to_le_bytes());
    unsafe{
        ncg_report(12,r.as_ptr(),64,false);
        assert_eq!(ncg_right_stick(&mut x,&mut y),12);
        assert_eq!([x,y],[1.,1.]);
        r[3]=0;r[4]=255;
        ncg_report(99,r.as_ptr(),64,false);
        assert_eq!(ncg_right_stick(&mut x,&mut y),12);
        assert_eq!([x,y],[1.,1.]);
    }
    let mut mask=0;
    unsafe{assert_eq!(ncg_buttons(&mut mask),12);}
    assert_eq!(mask,39);
    ncg_detach(12); assert_eq!(ncg_turn(true).right,0.);
    unsafe{assert_eq!(ncg_buttons(&mut mask),0);}
    assert_eq!(mask,0);
    unsafe{assert_eq!(ncg_right_stick(&mut x,&mut y),0);}
    assert_eq!([x,y],[0.,0.]);
    // Existing configs migrate to auto slot zero; only integer slots accepted.
    let mut slot=99;
    unsafe{assert_eq!(ncg_backend(&mut slot),0);}
    assert_eq!(slot,0);
    for (backend,slot_text,expect_backend,expect_slot) in
        [("sdl3","9",2,8),("direct_hid","-3",1,0),("invalid","2.5",0,0),("auto","3",0,3)] {
        let text=format!("[controller]\ngyro_activation=always\ngyro_backend={backend}\ngyro_sdl_slot={slot_text}");
        unsafe{ncg_config(text.as_ptr(),text.len());assert_eq!(ncg_backend(&mut slot),expect_backend);}
        assert_eq!(slot,expect_slot);
    }
    // Same numeric ID across APIs is still a distinct transport. A second
    // owner cannot acquire, detach or submit samples on the first owner's behalf.
    assert!(ncg_sdl_attach(12));
    assert!(!ncg_sdl_attach(22));
    unsafe {ncg_attach(12,std::ptr::null(),0)};
    ncg_detach(12);
    assert!(source().sdl && source().id==12);
    let w=[0.0f32,1.,0.];let a=[0.0f32,9.80665,0.];
    let mut ticks=1_000_000_000u64;
    for space in ["player","world","local_yaw","local_roll","local_yaw_roll","laser_pointer"] {
        let text=format!("[controller]\ngyro_activation=always\ngyro_space={space}\ngyro_touch_pause=on\ngyro_deadzone=0\ngyro_tightening=0");
        unsafe{ncg_config(text.as_ptr(),text.len())}
        for _ in 0..10 {
            ticks+=4_000_000;
            unsafe{ncg_sdl_report(12,ticks,0,w.as_ptr(),a.as_ptr(),false);}
            let t=ncg_turn(true);assert!(t.right.is_finite()&&t.up.is_finite());
            thread::sleep(Duration::from_millis(4));
        }
        ticks+=4_000_000;
        unsafe{ncg_sdl_report(12,ticks,0,w.as_ptr(),a.as_ptr(),true);}
        let t=ncg_turn(true);assert_eq!([t.right,t.up],[0.,0.]);
    }
    unsafe {
        assert_eq!(ncg_right_stick(&mut x,&mut y),0);
        assert_eq!(ncg_buttons(&mut mask),0);
    }
    assert!(!ncg_touch_recenter(true));
    ncg_sdl_controls(12,0,0.5,-1.,0xff,0x101,0,0,0.,0.);
    assert_eq!(ncg_input_capabilities(),0x101);
    unsafe{
        assert_eq!(ncg_right_stick(&mut x,&mut y),12);
        assert_eq!([x,y],[0.5,-1.]);
        assert_eq!(ncg_buttons(&mut mask),12);
        assert_eq!(mask,1);
    }
    ncg_sdl_controls(99,0,1.,1.,0xff,0x1ff,2,4,0.7,0.7);
    assert_eq!(ncg_input_capabilities(),0x101); // wrong owner ignored
    ncg_sdl_controls(12,0,0.,0.,0,0x80,1,0,0.,0.);
    unsafe{
        assert_eq!(ncg_right_stick(&mut x,&mut y),0);
        assert_eq!(ncg_buttons(&mut mask),12); // contact-only identity
        assert_eq!(mask,0);
    }
    ncg_sdl_controls(12,51_000_000,1.,1.,0x7f,0x1ff,2,9,0.5,0.5);
    assert_eq!(ncg_input_capabilities(),0);
    unsafe{assert_eq!(ncg_buttons(&mut mask),0);}
    ticks+=4_000_000;
    let invalid=[0.,201.,0.];
    unsafe{assert!(!ncg_sdl_report(12,ticks,0,invalid.as_ptr(),a.as_ptr(),false));}
    ncg_sdl_controls(12,0,1.,1.,0x7f,0x1ff,1,0,0.,0.);
    assert_eq!(ncg_input_capabilities(),0); // invalid motion cannot own camera axes
    ticks+=4_000_000;
    unsafe{assert!(ncg_sdl_report(12,ticks,0,w.as_ptr(),a.as_ptr(),false));}
    ncg_sdl_controls(12,0,1.,1.,0x7f,0x1ff,1,0,0.,0.);
    assert_eq!(ncg_input_capabilities(),0x1ff);
    ncg_sdl_detach(99);assert!(source().sdl);
    ncg_sdl_detach(12);assert_eq!(source().id,0);
    unsafe{ncg_attach(12,std::ptr::null(),0)}
    assert!(!ncg_sdl_attach(12));
    ncg_sdl_detach(12);assert_eq!(source().id,12);
    ncg_detach(12);
    ncg_close();assert!(!ncg_enabled());
 }
}
