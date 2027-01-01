// SPDX-License-Identifier: GPL-3.0-only
//! Selected SDL controller input snapshots; no synthetic actions are emitted.
use std::time::{Duration,Instant};
use crate::touch_tap::{Contact,Touch};
pub(super) const BUTTONS:u32=0x7f;
pub(super) const CONTACT:u32=1<<7;
pub(super) const STICK:u32=1<<8;
const MAX_AGE:Duration=Duration::from_millis(50);
#[derive(Clone,Copy)]
struct Snapshot{
    at:Instant, capabilities:u32, stick:[f32;2], buttons:u32, touch:Touch
}
#[derive(Default)]
pub(super) struct SdlControls { data:Option<Snapshot> }
impl SdlControls {
    #[allow(clippy::too_many_arguments)]
    pub(super) fn update(&mut self,now:Instant,age_ns:u64,x:f32,y:f32,buttons:u32,
        mut capabilities:u32,kind:u8,id:u8,tx:f32,ty:f32) {
        let age=Duration::from_nanos(age_ns);
        if age>MAX_AGE{self.data=None;return}
        let Some(at)=now.checked_sub(age) else{self.data=None;return};
        // Out-of-order events cannot release a held contact or revive stale input.
        if self.data.is_some_and(|old|at<=old.at){return}
        capabilities&=BUTTONS|CONTACT|STICK;
        let stick=if (capabilities&STICK)!=0&&x.is_finite()&&y.is_finite()
            &&(-1.0..=1.0).contains(&x)&&(-1.0..=1.0).contains(&y){[x,y]}
        else {capabilities&=!STICK;[0.,0.]};
        let buttons=buttons&capabilities&BUTTONS;
        let touch=if capabilities&CONTACT==0||buttons&4!=0{Touch::Invalid}
        else{
            match kind{
                1=>Touch::Neutral,
                2 if tx.is_finite()&&ty.is_finite()&&(0.0..=1.0).contains(&tx)&&(0.0..=1.0).contains(&ty)=>
                    Touch::One(Contact{id,x:(tx*1919.).round() as u16,y:(ty*1079.).round() as u16}),
                _=>Touch::Invalid,
            }
        };
        self.data=Some(Snapshot{at,capabilities,stick,buttons,touch})
    }
    fn fresh(&self,now:Instant)->Option<Snapshot>{
        self.data.filter(|d|now.saturating_duration_since(d.at)<=MAX_AGE)
    }
    pub(super) fn capabilities(&self,now:Instant)->u32{
        self.fresh(now).map_or(0,|d|d.capabilities)
    }
    pub(super) fn stick(&self,now:Instant)->Option<[f32;2]>{
        let d=self.fresh(now)?;
        (d.capabilities&STICK!=0).then_some(d.stick)
    }
    pub(super) fn buttons(&self,now:Instant)->Option<u32>{
        let d=self.fresh(now)?;
        // Zero held buttons is still a valid selected-device identity.
        Some(d.buttons)
    }
    pub(super) fn touch(&self,now:Instant)->Option<(Instant,Touch)>{
        let d=self.fresh(now)?;
        (d.capabilities&CONTACT!=0).then_some((d.at,d.touch))
    }
}
#[cfg(test)]
mod tests{
    use super::*;
    #[test]fn controls_require_fresh_real_capabilities(){
        let mut c=SdlControls::default();let now=Instant::now();
        assert_eq!(c.capabilities(now),0);
        c.update(now,0,-1.,0.7,0xffffffff,STICK|CONTACT|1,2,3,1.,0.);
        assert_eq!(c.capabilities(now),STICK|CONTACT|1);
        assert_eq!(c.stick(now),Some([-1.,0.7]));
        assert_eq!(c.buttons(now),Some(1));
        assert_eq!(c.touch(now),Some((now,Touch::One(Contact{id:3,x:1919,y:0}))));
        assert_eq!(c.capabilities(now+MAX_AGE+Duration::from_nanos(1)),0);
        c.update(now+Duration::from_millis(1),0,f32::NAN,0.,0,STICK|CONTACT,2,9,0.5,0.5);
        assert_eq!(c.capabilities(now+Duration::from_millis(1)),CONTACT);
        assert!(c.stick(now+Duration::from_millis(1)).is_none());
        c.update(now+Duration::from_millis(2),0,0.,0.,4,CONTACT|4,1,0,0.,0.);
        assert_eq!(c.touch(now+Duration::from_millis(2)).unwrap().1,Touch::Invalid);
        c.update(now+Duration::from_millis(3),0,0.,0.,0,CONTACT,3,0,0.,0.);
        assert_eq!(c.touch(now+Duration::from_millis(3)).unwrap().1,Touch::Invalid);
        c.update(now+Duration::from_millis(4),0,0.,0.,0,CONTACT,2,1,-0.1,0.);
        assert_eq!(c.touch(now+Duration::from_millis(4)).unwrap().1,Touch::Invalid);
        c.update(now+Duration::from_millis(5),0,0.,0.,0,CONTACT,1,0,0.,0.);
        assert_eq!(c.touch(now+Duration::from_millis(5)).unwrap().1,Touch::Neutral);
        c.update(now+Duration::from_millis(6),2_000_000,0.,0.,0,CONTACT,2,1,0.2,0.3);
        assert_eq!(c.touch(now+Duration::from_millis(6)).unwrap().1,Touch::Neutral);
        c.update(now+Duration::from_millis(7),51_000_000,0.,0.,0,STICK|CONTACT,1,0,0.,0.);
        assert_eq!(c.capabilities(now+Duration::from_millis(7)),0);
    }
}
