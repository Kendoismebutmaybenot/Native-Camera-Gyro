// SPDX-License-Identifier: GPL-3.0-only
//! Convert SDL3 sensor timestamps (ns, device clock) to Rust monotonic time.
//! SDL already reports angular velocity in rad/s & acceleration in m/s² in
//! the same coordinate convention used by the gyro tracker. Do not rescale.
use std::time::{Duration,Instant};
use crate::gyro::Sample;
const MAX_GAP:Duration=Duration::from_millis(50);

#[derive(Default)]
pub(super) struct SdlLatest {
    clock:Option<(u64,Instant)>,
}
// An invalid/stale/gapped report clears the core's pending motion. Ignore
// duplicates/out-of-order reports without updating the sample clock.
pub(super) enum Update { Ignored, Clear, Sample(Sample) }

impl SdlLatest {
    pub(super) fn update(&mut self,now:Instant,ns:u64,w:[f32;3],a:[f32;3],touch:bool)->Update {
        // Reject absent timestamps, non-finite sensors and nonsensical ranges.
        // An accel magnitude of zero may be valid freefall; never invent gravity.
        if ns==0 || w.iter().chain(&a).any(|x|!x.is_finite())
            || w.iter().any(|x|x.abs()>200.) || a.iter().any(|x|x.abs()>200.) {
            // Retain the last timestamp watermark across invalid packets.
            return Update::Clear
        }
        let sampled=if let Some((prior,at))=self.clock {
            if ns<=prior {
                if now.saturating_duration_since(at)>MAX_GAP {
                    // Stale stream must clear without forgetting the timestamp.
                    // A repeated event must never become fresh again. Device
                    // clock reset requires an explicit controller reconnect.
                    return Update::Clear
                }
                return Update::Ignored
            }
            let delta=Duration::from_nanos(ns-prior);
            if delta>MAX_GAP {
                self.clock=Some((ns,now));return Update::Clear
            }
            // At most 0.1% sensor drift correction, never timestamp after receipt.
            let adjusted=Duration::from_nanos((ns-prior)+(ns-prior)/1000);
            at.checked_add(adjusted).unwrap_or(now).min(now)
        }else{now};
        self.clock=Some((ns,sampled));
        if now.saturating_duration_since(sampled)>MAX_GAP {return Update::Clear}
        Update::Sample((sampled,w,a,touch))
    }
}
#[cfg(test)]
mod tests{
    use super::*;
    #[test] fn preserve_si_axes_and_sensor_timing(){
        let t=Instant::now();let mut s=SdlLatest::default();
        let w=[1.,-2.,3.];let a=[0.,9.80665,-0.5];
        let report=|s:&mut SdlLatest,ms:u64,ns:u64,touch|s.update(t+Duration::from_millis(ms),ns,w,a,touch);
        match report(&mut s,0,1000000000,true){
            Update::Sample((at,g,acc,touch))=>{assert_eq!(at,t);assert_eq!(g,w);assert_eq!(acc,a);assert!(touch);}
            _=>panic!("initial sample lost")
        }
        assert!(matches!(report(&mut s,12,1000000000,false),Update::Ignored));
        assert!(matches!(report(&mut s,13,999999999,false),Update::Ignored));
        match report(&mut s,20,1005000000,false) {
            Update::Sample((at,..))=>assert_eq!(at,t+Duration::from_nanos(5005000)),
            _=>panic!("fresh sample lost")
        }
        assert!(matches!(report(&mut s,65,1010000000,false),Update::Clear)); // buffered motion stale
        assert!(matches!(report(&mut s,70,1080000000,false),Update::Clear)); // sensor gap
        assert!(matches!(report(&mut s,75,1085000000,false),Update::Sample(_)));
        assert!(matches!(report(&mut s,130,1085000000,false),Update::Clear)); // stalled duplicate
        assert!(matches!(report(&mut s,131,1085000000,false),Update::Clear)); // still stale
        assert!(matches!(report(&mut s,132,1,false),Update::Clear)); // old clock, not fresh
        s=SdlLatest::default();
        assert!(matches!(report(&mut s,133,1,false),Update::Sample(_))); // explicit reconnect
    }
    #[test] fn batch_preserves_sensor_spacing(){
        let end=Instant::now();let mut clock=SdlLatest::default();
        let w=[0.,1.,0.];let a=[0.,9.81,0.];
        for i in 0u64..=5{
            let at=end-Duration::from_millis(20-i*4);
            match clock.update(at,1_000_000_000+i*4_000_000,w,a,false){
                Update::Sample((sampled,..))=>assert_eq!(sampled,at),
                _=>panic!("batched sample lost")
            }
        }
    }
    #[test] fn reject_invalid_axes_and_clock(){
        let mut s=SdlLatest::default();let t=Instant::now();
        for w in [[f32::NAN,0.,0.],[0.,f32::INFINITY,0.],[0.,0.,201.]] {
            assert!(matches!(s.update(t,1,w,[0.,9.8,0.],false),Update::Clear));
        }
        assert!(matches!(s.update(t,0,[0.;3],[0.,9.8,0.],false),Update::Clear));
        assert!(matches!(s.update(t,1,[0.;3],[f32::NAN,0.,0.],false),Update::Clear));
    }
}
