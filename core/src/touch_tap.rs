// SPDX-License-Identifier: GPL-3.0-only
//! Debounced two-tap recognizer; reports only a gesture, never injects buttons.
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
// The gesture accepts quick natural fingertip taps at different pad positions.
// Durations and movement within each tap matter, not where it lands on the pad.
// A brief contact dropout must not turn one press/hold into two taps. Preserve
// its original duration and movement bound until a clean release is observed.
const MAX_REPORT_GAP:Duration=Duration::from_millis(75);
const MIN_TAP:Duration=Duration::from_millis(6);
const MAX_TAP:Duration=Duration::from_millis(280);
const RELEASE_SETTLE:Duration=Duration::from_millis(10);
const MAX_INTERVAL:Duration=Duration::from_millis(450);
const TAP_RADIUS:i32=120;
fn nearby(a:Contact,b:Contact, radius:i32)->bool {
    let dx=i32::from(a.x)-i32::from(b.x);let dy=i32::from(a.y)-i32::from(b.y);
    dx*dx+dy*dy<=radius*radius
}
#[derive(Clone, Copy, Debug)]
struct Press { started:Instant, origin:Contact, second:bool }
impl Press {
    fn valid_duration(self, released:Instant)->bool {
        (MIN_TAP..=MAX_TAP).contains(&released.duration_since(self.started))
    }
}
#[derive(Clone, Copy, Debug, Default)]
enum Phase {
    #[default]
    Disarmed,
    Idle,
    Down(Press),
    Releasing{press:Press,released:Instant},
    Between{released:Instant},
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
        // Never treat an actual click or two simultaneous fingers as taps.
        if touch==Touch::Invalid {self.phase=Disarmed;return false}
        let down=|origin,second|Down(Press{started:at,origin,second});
        self.phase=match (self.phase,touch) {
            (Disarmed,Touch::Neutral)=>Idle,
            (Disarmed,_)=>Disarmed,
            (Idle,Touch::Neutral)=>Idle,
            (Idle,Touch::One(origin))=>down(origin,false),
            (Down(press),Touch::One(p))=>{
                if p.id==press.origin.id && nearby(p,press.origin,TAP_RADIUS) && at.duration_since(press.started)<=MAX_TAP {
                    Down(press)
                } else {Disarmed}
            }
            (Down(press),Touch::Neutral)=>{
                if at.duration_since(press.started)>MAX_TAP {Idle}
                else {Releasing{press,released:at}}
            }
            (Releasing{press,released},Touch::Neutral)=>{
                if at.duration_since(released)<RELEASE_SETTLE {Releasing{press,released}}
                else if !press.valid_duration(released) {Idle}
                else if press.second {self.phase=Idle;return true}
                else {Between{released}}
            }
            (Releasing{mut press,released},Touch::One(p))=>{
                let gap=at.duration_since(released);
                if gap<RELEASE_SETTLE {
                    // Merge a short neutral glitch, even if firmware reassigned
                    // the contact ID. Keep the original origin and press start.
                    if nearby(press.origin,p,TAP_RADIUS)&&at.duration_since(press.started)<=MAX_TAP {
                        press.origin.id=p.id;
                        Down(press)
                    } else {Disarmed}
                } else {
                    // Polling can miss intermediate neutral samples; a fresh
                    // down following a long-enough neutral interval confirms
                    // the first release too. Do not launch recenter while down.
                    down(p,!press.second&&press.valid_duration(released)&&gap<=MAX_INTERVAL)
                }
            }
            (Between{released},Touch::Neutral)=>{
                if at.duration_since(released)>MAX_INTERVAL {Idle}
                else {Between{released}}
            }
            (Between{released},Touch::One(p))=>down(p,at.duration_since(released)<=MAX_INTERVAL),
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
    #[test] fn valid_two_taps_fire_on_second_stable_release_only(){
        let a=p(5,500,600);let b=p(6,1300,400);let n=Touch::Neutral;
        assert_eq!(run(&[(0,n),(10,a),(40,a),(60,n),(90,n),(110,b),(140,b),(160,n),(169,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(40,a),(60,n),(90,n),(110,b),(140,b),(160,n),(170,n),(200,n)]),1);
        // Quick taps and a short gap, including no intervening neutral packet
        // before the second touch. Different locations are intentionally accepted.
        assert_eq!(run(&[(0,n),(10,a),(18,n),(30,b),(40,n),(50,n)]),1);
        // Leisurely taps, mild natural finger travel, and a long but intentional
        // two-tap interval across irregular 30/60 Hz polling.
        let mut events=vec![(0,n),(33,a)];
        for ms in [66,99,132,165,198,231,264] {events.push((ms,p(5,590,650)))}
        for ms in [297,340,405,468,530,595,662,704] {events.push((ms,n))}
        events.extend([(715,b),(748,p(6,1250,435)),(781,p(6,1260,460)),(814,n),(847,n)]);
        assert_eq!(run(&events),1);
        // A brief neutral glitch with a changed ID inside the first or second
        // tap must be merged, and cannot prematurely produce a recenter.
        let trace=[(0,n),(10,a),(40,n),(45,p(7,540,600)),(65,n),(100,b),
                   (125,n),(130,p(8,1275,420)),(155,n),(165,n),(180,n)];
        assert_eq!(run(&trace),1);
        assert_eq!(run(&trace[..9]),0);
        assert_eq!(run(&[(0,n),(10,a),(50,n),(55,p(7,540,600)),(90,n),(100,n),(110,n)]),0);
    }
    #[test] fn invalid_taps_never_recenter(){
        let a=p(5,500,600);let b=p(6,1400,400);let n=Touch::Neutral;
        // Actual click, simultaneous/replaced contact, and swiping outside the
        // travel radius disarm even if the finger returns to the start.
        for first in [Touch::Invalid,p(9,500,600),p(5,630,600)]{
            assert_eq!(run(&[(0,n),(10,a),(30,first),(40,a),(60,n),(80,n),(110,b),(140,b),(160,n),(180,n)]),0);
        }
        assert_eq!(run(&[(0,a),(40,a),(60,n),(110,b),(140,b),(160,n),(180,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(12,n),(50,b),(80,b),(100,n),(120,n)]),0);
        // Even brief dropouts cannot turn a continuous hold into two taps.
        assert_eq!(run(&[(0,n),(10,a),(60,a),(110,a),(160,a),(210,n),(215,a),
                         (265,a),(315,a),(335,n),(355,n),(385,b),(425,b),(455,n),(475,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(60,n),(80,n),(110,b),(130,Touch::Invalid),(160,n),(180,n)]),0);
        // Bounce/click during second release confirmation cancels it.
        assert_eq!(run(&[(0,n),(10,a),(60,n),(100,b),(140,n),(145,Touch::Invalid),(160,n),(180,n)]),0);
        assert_eq!(run(&[(0,n),(10,a),(60,n),(200,b),(230,b),(260,n),(280,n)]),0);
        // A report gap or a pause between touches expires the first tap.
        assert_eq!(run(&[(0,n),(10,a),(60,n),(85,n),(150,n),(215,n),(280,n),(345,n),
                         (410,n),(475,n),(525,b),(550,n),(570,n)]),0);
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
