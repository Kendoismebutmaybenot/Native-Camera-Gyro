// SPDX-License-Identifier: GPL-3.0-only
//! Narrow in-process adapter: no filesystem, process or controller output API. Angles are radians.
mod gyro;
mod gyro_math;
mod gyro_report;
use std::sync::{LazyLock,Mutex};
use std::time::Instant;
use gyro::{PadConnection,Settings};
use gyro_report::{Calibration,Latest,Raw};
#[derive(Default)]
struct Source { id: u64, latest: Latest, calibration: Calibration }
static SOURCE: LazyLock<Mutex<Source>>=LazyLock::new(||Mutex::new(Source::default()));
fn source()->std::sync::MutexGuard<'static,Source> { SOURCE.lock().unwrap_or_else(|e|e.into_inner()) }

#[unsafe(no_mangle)]
pub extern "C" fn ncg_mode()->u8 { gyro::mode() }
#[unsafe(no_mangle)]
pub extern "C" fn ncg_activation()->u8 { gyro::activation() }
#[unsafe(no_mangle)]
pub extern "C" fn ncg_enabled()->bool { gyro::mode()!=0 }
#[unsafe(no_mangle)]
pub extern "C" fn ncg_status()->u8 { gyro::calibration_status() }
#[unsafe(no_mangle)]
pub extern "C" fn ncg_calibrate(){gyro::request_calibration();}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_config(data:*const u8,n:usize) {
    if data.is_null() || n>16384{return}
    let bytes=unsafe{std::slice::from_raw_parts(data,n)};
    let Ok(text)=std::str::from_utf8(bytes) else {return};
    let mut cfg=gyro::parse_settings(text);
    cfg.calibration_request=gyro::settings().calibration_request;
    gyro::set_settings(cfg);
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn ncg_attach(id:u64,feature:*const u8,n:usize){
    if id==0 || n>256{return}
    let b=if feature.is_null(){&[][..]}else{unsafe{std::slice::from_raw_parts(feature,n)}};
    let mut s=source();
    if s.id!=id {
        *s=Source{id, calibration:Calibration::from_feature(b), latest:Latest::default()};
        gyro::poll(&gyro::settings(), Some(PadConnection::Hid(id)),None,false);
    }
}
#[unsafe(no_mangle)]
pub extern "C" fn ncg_detach(id:u64){
    let mut s=source();
    if s.id==id {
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
    if !ncg_enabled()||id==0||data.is_null()||n>256{return}
    let report=unsafe{std::slice::from_raw_parts(data,n)};
    let now=Instant::now();
    let mut s=source();
    if id!=s.id{return}
    s.latest.update(now,parse_report(report,bt));
    let sample=s.latest.sample(now,&s.calibration);
    gyro::poll(&gyro::settings(),Some(PadConnection::Hid(id)),sample,true);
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
    let mut s=source();
    *s=Source::default();
    gyro::set_settings(Settings::default());
    gyro::focus_lost();
}
#[cfg(test)]
mod abi_tests{
 use super::*;
 use std::{thread,time::Duration};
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
    ncg_detach(12); assert_eq!(ncg_turn(true).right,0.);
    ncg_close();assert!(!ncg_enabled());
 }
}
