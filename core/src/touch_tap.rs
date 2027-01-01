// SPDX-License-Identifier: GPL-3.0-only
//! Conservative two-tap recognizer; reports only a gesture, never injects buttons.
use std::time::{Duration, Instant};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) struct Contact { pub id: u8, pub x: u16, pub y: u16 }
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Touch { Neutral, One(Contact), Invalid }
impl Touch {
    pub(super) fn read(a: &[u8], b: &[u8], clicked: bool) -> Self {
        if clicked || a.len()!=4 || b.len()!=4 {return Self::Invalid}
        let (active_a,active_b)=(a[0]&128==0,b[0]&128==0);
        let p=match (active_a,active_b) {
            (false,false)=>return Self::Neutral,
            (true,true)=>return Self::Invalid,
            (true,false)=>a,
            (false,true)=>b,
        };
        let (x,y)=(u16::from(p[1]) | (u16::from(p[2]&15)<<8),
                   u16::from(p[2]>>4) | (u16::from(p[3])<<4));
        if x>=1920 || y>=1080 {return Self::Invalid}
        Self::One(Contact{id:p[0]&127,x,y})
    }
}
const MAX_REPORT_GAP:Duration=Duration::from_millis(50);
fn nearby(a:Contact,b:Contact, radius:i32)->bool {
    let dx=i32::from(a.x)-i32::from(b.x);let dy=i32::from(a.y)-i32::from(b.y);
    dx*dx+dy*dy<=radius*radius
}
#[derive(Clone, Copy, Debug, Default)]
enum Phase {
    #[default] Disarmed,
    Idle,
    Down{started:Instant, origin:Contact, second:bool},
    Between{released:Instant, origin:Contact},
}
#[derive(Default)]
pub(super) struct DoubleTap { phase:Phase, last:Option<Instant> }
impl DoubleTap {
    pub(super) fn reset(&mut self){*self=Self::default();}
    /// Process actual sample time (not frame time); duplicates cannot create edges.
    /// A held contact after reset is ignored until a clean neutral packet.
    pub(super) fn update(&mut self,at:Instant,touch:Touch)->bool {
        if let Some(last)=self.last {
            if at==last {return false}
            if at<last || at.duration_since(last)>MAX_REPORT_GAP {self.reset();}
        }
        self.last=Some(at);
        use Phase::*;
        if touch==Touch::Invalid {self.phase=Disarmed;return false}
        self.phase=match (self.phase,touch) {
            (Disarmed,Touch::Neutral)=>Idle,
            (Disarmed,_)=>Disarmed,
            (Idle,Touch::Neutral)=>Idle,
            (Idle,Touch::One(origin))=>Down{started:at,origin,second:false},
            (Down{started,origin,second},Touch::One(p))=>{
                if p.id==origin.id && nearby(p,origin,40) && at.duration_since(started)<=Duration::from_millis(180) {
                    Down{started,origin,second}
                } else {Disarmed}
            }
            (Down{started,origin,second},Touch::Neutral)=>{
                let ms=at.duration_since(started);
                if ms<Duration::from_millis(20) || ms>Duration::from_millis(180) {Idle}
                else if second {self.phase=Idle;return true}
                else {Between{released:at,origin}}
            }
            (Between{released,origin},Touch::Neutral)=>{
                if at.duration_since(released)>Duration::from_millis(300) {Idle}
                else {Between{released,origin}}
            }
            (Between{released,origin},Touch::One(p))=>{
                let gap=at.duration_since(released);
                if gap<Duration::from_millis(25) {Disarmed}
                else {Down{started:at,origin:p,second:gap<=Duration::from_millis(300)&&nearby(origin,p,100)}}
            }
            (_,Touch::Invalid)=>Disarmed,
        };
        false
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn p(id:u8,x:u16,y:u16)->Touch{Touch::One(Contact{id,x,y})}
    fn run(events:&[(u64,Touch)])->usize{
        let t=Instant::now();let mut d=DoubleTap::default();
        events.iter().filter(|(ms,touch)|d.update(t+Duration::from_millis(*ms),*touch)).count()
    }
    #[test] fn valid_two_taps_fire_on_second_release_only(){
        let a=p(5,500,600);let b=p(6,501,599);let n=Touch::Neutral;
        assert_eq!(run(&[(0,n),(10,a),(40,a),(60,n),(90,n),(110,b),(140,b),(160,n),(170,n)]),1);
        assert_eq!(run(&[(0,n),(10,a),(40,a),(60,n),(90,n),(110,b),(140,b)]),0);
    }
    #[test] fn invalid_taps_never_recenter(){
        let a=p(5,500,600);let b=p(6,501,599);let n=Touch::Neutral;
        for first in [Touch::Invalid,p(9,500,600),p(5,550,600)]{
            assert_eq!(run(&[(0,n),(10,a),(30,first),(60,n),(110,b),(140,b),(160,n)]),0);
        }
        assert_eq!(run(&[(0,a),(40,a),(60,n),(110,b),(140,b),(160,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(15,n),(50,b),(80,b),(100,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(60,a),(110,a),(160,a),(200,n),(250,b),(280,b),(300,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(60,n),(70,b),(100,n),(150,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(60,n),(120,Touch::Invalid),(140,b),(160,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(60,n),(200,b),(230,b),(260,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(60,n),(95,p(6,700,600)),(145,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(60,n),(85,n),(135,n),(185,n),(235,n),(285,n),(335,n),(385,b),(435,n)]),0);
    }
    #[test] fn wire_decode_checks_click_multitouch_and_bounds(){
        let idle=[128,255,255,255];let contact=[17,0x34,0x52,0x12]; // x=0x234 y=0x125
        assert_eq!(Touch::read(&contact,&idle,false),p(17,0x234,0x125));
        assert_eq!(Touch::read(&idle,&contact,false),p(17,0x234,0x125));
        assert_eq!(Touch::read(&idle,&idle,false),Touch::Neutral);
        assert_eq!(Touch::read(&contact,&idle,true),Touch::Invalid);
        assert_eq!(Touch::read(&contact,&contact,false),Touch::Invalid);
        assert_eq!(Touch::read(&[0,255,255,255],&idle,false),Touch::Invalid);
        assert_eq!(Touch::read(&contact[..2],&idle,false),Touch::Invalid);
    }
    #[test] fn reset_and_duplicate_guard(){
        let t=Instant::now();let mut d=DoubleTap::default();
        let a=p(5,500,600);let n=Touch::Neutral;
        let ts=|ms|t+Duration::from_millis(ms);
        assert!(!d.update(ts(0),n));assert!(!d.update(ts(10),a));
        assert!(!d.update(ts(50),n));assert!(!d.update(ts(50),a));
        assert!(!d.update(ts(100),a));d.reset();
        assert!(!d.update(ts(150),n));assert!(!d.update(ts(180),a));assert!(!d.update(ts(230),n));
    }
}
