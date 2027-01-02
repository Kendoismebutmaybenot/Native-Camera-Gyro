//! Gyro belongs to one actual pad connection, never a keyboard or synthetic Xbox pad.
//! Only the title's camera tick decides whether motion may steer the camera. A new
//! gate or controller starts fresh; no motion from menus or braking is replayed.
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{LazyLock, Mutex};
use std::time::{Duration, Instant};

use super::gyro_math::Tracker;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum PadConnection {
    Hid(u64),
    Sdl(u64),
}
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Settings {
    pub mode: u8,
    pub backend: u8, // Auto, Direct HID, SDL3
    pub sdl_slot: u8, // 0 automatic or 1..8
    pub steam_deck_hid: bool, // explicit experimental opt-in only
    // Bit 0 = foot aiming, 1 = foot not aiming, 2 = vehicle aiming,
    // 3 = vehicle not aiming. Persistent even when another preset is selected.
    pub custom_mask: u8,
    pub space: u8,
    pub sensitivity: f32,
    pub sensitivity_y: f32,
    pub ads_multiplier: f32,
    pub deadzone: f32,
    pub tighten: f32,
    pub touch_pause: bool,
    pub flick: bool,
    pub flick_threshold: f32,
    pub flick_duration: f32,
    pub recenter_button: u8,
    pub calibration_request: u32,
}
type GyroSettings = Settings;
impl Default for Settings {
    fn default() -> Self {
        Self { mode: 0, backend: 0, sdl_slot: 0, steam_deck_hid: false, custom_mask: 0b0011, space: 0, sensitivity: 2.5, sensitivity_y: 2.5, ads_multiplier: 1.0,
            deadzone: 0., tighten: 1.5, touch_pause: true, flick: false, flick_threshold: 0.90, flick_duration: 0.1, recenter_button: 8, calibration_request: 0 }
    }
}
fn lock<T>(state: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    state.lock().unwrap_or_else(std::sync::PoisonError::into_inner)
}
// Mode and mask must be observed as a coherent snapshot by the camera thread.
static ACTIVATION: std::sync::atomic::AtomicU8 = std::sync::atomic::AtomicU8::new(0b0011_0000);
fn activation_value(s: &Settings) -> u8 { (s.custom_mask & 0xf) << 4 | (s.mode & 0xf) }
pub fn activation() -> u8 { ACTIVATION.load(Ordering::Acquire) }
static SETTINGS: LazyLock<Mutex<Settings>> = LazyLock::new(|| {
    let value = read_settings();
    ACTIVATION.store(activation_value(&value), Ordering::Release);
    SENSOR.store(value.mode != 0, Ordering::Release);
    Mutex::new(value)
});
/// The camera's off path is one atomic load; settings() primes it at install.
pub fn mode() -> u8 { activation() & 0xf }
static STATUS: std::sync::atomic::AtomicU8 = std::sync::atomic::AtomicU8::new(0);
fn status(value: u8) {
    STATUS.store(value, Ordering::Release);
}
pub fn calibration_status() -> u8 { STATUS.load(Ordering::Acquire) }
pub fn settings() -> Settings { *lock(&SETTINGS) }
fn ads_gain(value: f32) -> f32 {
    if !value.is_finite() { return 1.; }
    (value.clamp(0.1,3.)*10.).round()/10.
}
pub fn set_settings(mut value: Settings) {
    let finite = |x: f32, fallback: f32| if x.is_finite() { x.clamp(0.,10.) } else { fallback };
    if value.mode > 4 { value.mode = 0; }
    if value.backend > 2 { value.backend = 0; }
    value.sdl_slot = value.sdl_slot.min(8);
    value.custom_mask &= 0xf;
    value.space = value.space.min(5);
    value.sensitivity = (finite(value.sensitivity,2.5)*10.).round()/10.;
    value.sensitivity_y = (finite(value.sensitivity_y,2.5)*10.).round()/10.;
    value.ads_multiplier = ads_gain(value.ads_multiplier);
    value.deadzone = finite(value.deadzone,0.);
    value.tighten = finite(value.tighten,1.5);
    value.flick_threshold = finite(value.flick_threshold,0.9).clamp(0.5,0.95);
    value.flick_duration = finite(value.flick_duration,0.1).clamp(0.05,0.25);
    if value.recenter_button > 8 { value.recenter_button=0; }
    let mut current = lock(&SETTINGS);
    if *current != value {
        let mut motion = lock(&STATE);
        motion.clear();
        if value.mode == 0 {
            if motion.calibration.take().is_some() || motion.request != value.calibration_request { status(4); }
            motion.request = value.calibration_request;
        }
        SENSOR.store(value.mode != 0, Ordering::Release);
        *current = value;
        ACTIVATION.store(activation_value(&value), Ordering::Release);
    }
}
/// Fix the request to the connection the player currently controls. The next
/// frame may have a different pad; its samples must not finish this request.
pub fn request_calibration() {
    let mut current = lock(&SETTINGS);
    let mut motion = lock(&STATE);
    if current.mode == 0 { status(4); return; }
    current.calibration_request = current.calibration_request.wrapping_add(1);
    motion.begin_calibration(current.calibration_request, Instant::now());
}
pub(super) fn parse_settings(text: &str) -> Settings {
    let mut s = Settings::default();
    let mut controller = false;
    for line in text.lines() {
        let line = line.trim().trim_start_matches('\u{feff}');
        if line.starts_with('[') {
            controller = line.eq_ignore_ascii_case("[controller]");
            continue;
        }
        if !controller || line.starts_with(';') || line.starts_with('#') { continue; }
        let Some((key, val)) = line.split_once('=') else { continue };
        let key = key.trim().to_ascii_lowercase();
        let val = val.split([';', '#']).next().unwrap_or_default().trim().to_ascii_lowercase();
        let number = |fallback| val.parse::<f32>().ok().filter(|x| x.is_finite())
            .map(|x| x.clamp(0.,10.)).unwrap_or(fallback);
        match key.as_str() {
            "gyro_backend" => s.backend = match val.as_str() {
                "direct_hid" => 1, "sdl3" => 2, _ => 0
            },
            "gyro_sdl_slot" => s.sdl_slot = val.parse::<i32>().ok().map(|n|n.clamp(0,8) as u8).unwrap_or(0),
            "gyro_steam_deck_hid" => s.steam_deck_hid = matches!(val.as_str(),"true"|"on"|"1"),
            "gyro_activation" => s.mode = match val.as_str() {
                "always" => 1, "aiming" => 2, "on_foot" => 3, "custom" => 4, _ => 0
            },
            "gyro_custom_on_foot_aiming" | "gyro_custom_on_foot_not_aiming" |
            "gyro_custom_vehicle_aiming" | "gyro_custom_vehicle_not_aiming" => {
                let bit = match key.as_str() {
                    "gyro_custom_on_foot_aiming" => 1,
                    "gyro_custom_on_foot_not_aiming" => 2,
                    "gyro_custom_vehicle_aiming" => 4,
                    _ => 8,
                };
                match val.as_str() {
                    "true" | "on" | "1" => s.custom_mask |= bit,
                    "false" | "off" | "0" => s.custom_mask &= !bit,
                    _ => {}
                }
            },
            "gyro_space" => s.space = match val.as_str() {
                "world" => 1, "local_yaw" => 2, "local_roll" => 3, "local_yaw_roll" => 4, "laser" | "laser_pointer" => 5, _ => 0
            },
            "gyro_sensitivity_x" => s.sensitivity = (number(2.5)*10.).round()/10.,
            "gyro_sensitivity_y" => s.sensitivity_y = (number(2.5)*10.).round()/10.,
            "gyro_ads_multiplier" => s.ads_multiplier = ads_gain(number(1.)),
            "gyro_deadzone" => s.deadzone = number(0.),
            "gyro_tightening" => s.tighten = number(1.5),
            "gyro_touch_pause" => s.touch_pause = !matches!(val.as_str(), "0" | "false" | "off"),
            "flick_stick" => s.flick = matches!(val.as_str(), "true" | "on" | "1"),
            "flick_outer_threshold" => s.flick_threshold = number(0.9).clamp(0.5,0.95),
            "flick_duration" => s.flick_duration = number(0.1).clamp(0.05,0.25),
            "recenter_button" => s.recenter_button = match val.as_str() {
                "l3" => 1, "r3" => 2, "touchpad" => 3, "dpad_up" => 4,
                "dpad_right" => 5, "dpad_down" => 6, "dpad_left" => 7, "touchpad_double_tap" => 8, _ => 0
            },
            _ => {}
        }
    }
    s
}
fn read_settings() -> Settings { Settings::default() }
pub(super) type Sample = (Instant, [f32; 3], [f32; 3], bool);
const MAX_GAP: Duration = Duration::from_millis(50);
const CAMERA_GAP: Duration = Duration::from_millis(100);
static SENSOR: AtomicBool = AtomicBool::new(false);
pub(super) fn sensor_wanted() -> bool {
    SENSOR.load(Ordering::Acquire)
}
pub(super) fn focus_lost() {
    if sensor_wanted() {
        lock(&STATE).clear();
    }
}
static STATE: LazyLock<Mutex<Motion>> = LazyLock::new(|| Mutex::new(Motion::default()));

#[derive(Default)]
struct Motion {
    tracker: Tracker,
    owner: Option<PadConnection>,
    last: Option<Instant>,
    config: Option<(u8, u8)>,
    gate: Option<Instant>,
    since: Option<Instant>,
    pending: [f32; 2],
    blend: Option<(usize, u32, [f32; 2])>,
    request: u32,
    calibration: Option<Calibration>,
    touch_held: bool,
}

#[derive(Default)]
struct Calibration {
    sum: [f64; 3],
    count: u32,
    start: Option<Instant>,
}

fn magnitude(v: [f32; 3]) -> f32 {
    v[0].hypot(v[1]).hypot(v[2])
}

impl Calibration {
    fn push(&mut self, at: Instant, w: [f32; 3], a: [f32; 3]) -> Result<Option<[f32; 3]>, ()> {
        if magnitude(w) > 0.075 || !(9.1..=10.5).contains(&magnitude(a)) {
            return Err(());
        }
        let start = *self.start.get_or_insert(at);
        for (s, v) in self.sum.iter_mut().zip(w) {
            *s += f64::from(v);
        }
        self.count += 1;
        Ok(
            (self.count >= 24 && at.saturating_duration_since(start) >= Duration::from_secs(1))
                .then(|| self.sum.map(|x| (x / f64::from(self.count)) as f32)),
        )
    }
}

impl Motion {
    fn begin_calibration(&mut self, request: u32, now: Instant) {
        self.request = request;
        self.calibration = None;
        self.clear();
        if self.owner.is_none() {
            status(3);
        } else if self.last.is_none_or(|t| now.saturating_duration_since(t) > MAX_GAP) {
            status(4);
        } else {
            self.calibration = Some(Calibration::default());
            status(1);
        }
    }

    fn clear(&mut self) {
        self.gate = None;
        self.since = None;
        self.pending = [0.0; 2];
        self.blend = None;
        self.tracker.reset_baseline();
    }
    fn camera(
        &mut self,
        at: Instant,
        mode: u8,
        allowed: bool,
        block: usize,
        tick: u32,
    ) -> [f32; 2] {
        let previous = self.gate;
        if !allowed
            || self.config.map(|c| c.0) != Some(mode)
            || self.owner.is_none()
            || self.touch_held
            || self.calibration.is_some()
            || self
                .last
                .is_none_or(|last| at.saturating_duration_since(last) > MAX_GAP)
        {
            self.clear();
            return [0.0; 2];
        }
        if previous.is_none_or(|last| at.saturating_duration_since(last) > CAMERA_GAP) {
            self.clear();
            self.since = Some(at);
        }
        self.gate = Some(at);
        if let Some((old_block, old_tick, delta)) = self.blend
            && old_block != block
            && old_tick == tick
            && tick != 0
        {
            return delta;
        }
        let delta = std::mem::take(&mut self.pending);
        self.blend = Some((block, tick, delta));
        delta
    }
    fn poll(
        &mut self,
        s: &GyroSettings,
        at: Instant,
        owner: Option<PadConnection>,
        sample: Option<Sample>,
        input: bool,
    ) {
        let cfg = (s.mode, s.space);
        if self.config != Some(cfg) {
            self.clear();
            self.config = Some(cfg);
        }
        if self.owner != owner {
            if self.calibration.take().is_some() {
                status(3);
            }
            self.clear();
            self.owner = owner;
            self.last = None;
            self.touch_held = false;
            self.tracker = Tracker::default();
        }
        if s.calibration_request != self.request {
            self.request = s.calibration_request;
            self.calibration = None;
            self.clear();
            if owner.is_none() {
                status(3);
            } else if s.mode == 0
                || sample.is_none_or(|x| at.saturating_duration_since(x.0) > MAX_GAP)
            {
                status(4);
            } else {
                self.calibration = Some(Calibration::default());
                status(1);
            }
        }
        let fresh = sample.filter(|(t, w, a, _)| {
            at.saturating_duration_since(*t) <= MAX_GAP && w.iter().chain(a).all(|n| n.is_finite())
        });
        let Some((t, w, a, touched)) = fresh else {
            if self.calibration.take().is_some() {
                status(4);
            }
            self.clear();
            self.last = None;
            return;
        };
        self.touch_held = s.touch_pause && touched;
        if !input || self.touch_held || self.calibration.is_some() {
            self.clear();
        }
        if self.last.is_some_and(|last| t <= last) {
            return;
        }
        let previous = self.last.replace(t);
        let dt = previous.map_or(0., |old| t.saturating_duration_since(old).as_secs_f32());
        if dt > MAX_GAP.as_secs_f32() {
            self.clear();
            if self.calibration.take().is_some() {
                status(4);
            }
        }
        if let Some(cal) = &mut self.calibration {
            match cal.push(t, w, a) {
                Ok(Some(mean)) => {
                    self.tracker.set_bias(mean);
                    self.calibration = None;
                    status(2);
                }
                Ok(None) => {}
                Err(()) => {
                    self.calibration = None;
                    status(5);
                }
            }
            return;
        }
        let gate = self
            .gate
            .is_some_and(|g| at.saturating_duration_since(g) <= CAMERA_GAP)
            && self
                .since
                .zip(previous)
                .is_some_and(|(opened, prior)| prior >= opened);
        let paused = !input || self.touch_held || !gate || s.mode == 0;
        let d = self
            .tracker
            .step(s.space, w, a, dt, s.deadzone, s.tighten, paused);
        if !paused {
            self.pending[0] += d[0] * s.sensitivity;
            self.pending[1] += d[1] * s.sensitivity_y;
        }
    }
}

pub(super) fn poll(
    s: &GyroSettings,
    owner: Option<PadConnection>,
    sample: Option<Sample>,
    may_input: bool,
) {
    let enabled = s.mode != 0;
    let current = lock(&SETTINGS);
    if *current != *s { return; }
    let was = SENSOR.swap(enabled, Ordering::AcqRel);
    if !enabled && !was {
        return;
    }
    lock(&STATE).poll(s, Instant::now(), owner, sample, may_input);
}

pub fn camera(mode: u8, allowed: bool, block: usize, tick: u32) -> [f32; 2] {
    lock(&STATE).camera(Instant::now(), mode, allowed, block, tick)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn reads_only_controller_keys_and_defaults_off() {
        assert_eq!(parse_settings("[graphics]\ngyro_activation=always"), Settings::default());
        let value = parse_settings("[controller]\ngyro_activation=on_foot\ngyro_space=laser_pointer\ngyro_sensitivity_x=2.34\ngyro_sensitivity_y=NaN\ngyro_touch_pause=off");
        assert_eq!(value.mode, 3);
        assert_eq!(value.space, 5);
        assert_eq!(value.sensitivity, 2.3);
        assert_eq!(value.sensitivity_y, 2.5);
        assert!(!value.touch_pause);
    }

    #[test]
    fn release_defaults_and_explicit_legacy_choices() {
        let fresh=parse_settings("[controller]\ngyro_activation=on_foot");
        assert_eq!((fresh.sensitivity,fresh.sensitivity_y,fresh.ads_multiplier,fresh.recenter_button),(2.5,2.5,1.,8));
        assert!(!fresh.flick);
        let old=parse_settings("[controller]\ngyro_activation=on_foot\ngyro_sensitivity_x=2.0\ngyro_sensitivity_y=1.4\nrecenter_button=unbound");
        assert_eq!((old.sensitivity,old.sensitivity_y,old.ads_multiplier,old.recenter_button),(2.,1.4,1.,0));
    }

    #[test]
    fn custom_mask_parses_all_combinations_and_preserves_legacy_presets() {
        let keys=["gyro_custom_on_foot_aiming","gyro_custom_on_foot_not_aiming",
                  "gyro_custom_vehicle_aiming","gyro_custom_vehicle_not_aiming"];
        for mask in 0u8..16 {
            let mut data=String::from("[controller]\ngyro_activation=custom\n");
            for (i,k) in keys.iter().enumerate() {
                data.push_str(&format!("{k}={}\n", if mask & (1 << i) != 0 {"on"} else {"off"}));
            }
            let value=parse_settings(&data);
            assert_eq!(value.mode,4);
            assert_eq!(value.custom_mask,mask);
            assert_eq!(activation_value(&value),mask<<4|4);
        }
        for (name,mode) in [("off",0),("always",1),("aiming",2),("on_foot",3)] {
            let value=parse_settings(&format!("[controller]\ngyro_activation={name}"));
            assert_eq!(value.mode,mode);
            assert_eq!(value.custom_mask,3);
        }
        let value=parse_settings("[controller]\ngyro_activation=custom\ngyro_custom_on_foot_aiming=invalid\ngyro_custom_vehicle_aiming=1\ngyro_custom_vehicle_not_aiming=false");
        assert_eq!(value.custom_mask,7);
        assert_eq!(parse_settings("[controller]\ngyro_activation=invalid").mode,0);
    }

    #[test]
    fn changing_custom_mask_flushes_pending_motion() {
        set_settings(Settings { mode:4,custom_mask:3,..Default::default() });
        let now=Instant::now();
        {
            let mut m=lock(&STATE);
            m.gate=Some(now);m.pending=[9.,4.];m.blend=Some((2,3,[1.,1.]));
        }
        set_settings(Settings { mode:4,custom_mask:4,..Default::default() });
        assert_eq!(activation(),0x44);
        {
            let m=lock(&STATE);
            assert_eq!(m.pending,[0.;2]);assert!(m.blend.is_none() && m.gate.is_none());
        }
        set_settings(Settings::default());
    }

    #[test]
    fn preserves_quarter_steps_and_accepts_lmb_laser_name() {
        let value = parse_settings("[controller]\ngyro_space=laser\ngyro_deadzone=0.75\ngyro_tightening=1.25");
        assert_eq!(value.space, 5);
        assert_eq!(value.deadzone, 0.75);
        assert_eq!(value.tighten, 1.25);
    }

    #[test]
    fn new_gate_blend_touch_and_stall_never_replay_stale_motion() {
        let t = Instant::now();
        let mut state = Motion {
            config: Some((2, 0)),
            owner: Some(PadConnection::Hid(1)),
            last: Some(t),
            pending: [8., 9.],
            ..Default::default()
        };
        assert_eq!(state.camera(t, 2, true, 1, 1), [0.; 2]);
        state.pending = [0.2, 0.3];
        assert_eq!(state.camera(t, 2, true, 1, 2), [0.2, 0.3]);
        assert_eq!(state.camera(t, 2, true, 2, 2), [0.2, 0.3]);
        state.pending = [1., 1.];
        assert_eq!(state.camera(t, 2, false, 1, 3), [0.; 2]);
        assert_eq!(state.camera(t, 2, true, 1, 4), [0.; 2]);
        state.touch_held = true;
        state.pending = [8., 9.];
        assert_eq!(state.camera(t, 2, true, 2, 4), [0.; 2]);
        state.touch_held = false;
        state.pending = [6., 7.];
        assert_eq!(
            state.camera(t + Duration::from_secs(1), 2, true, 1, 5),
            [0.; 2]
        );
    }
    #[test]
    fn transitions_drop_old_samples_and_cancel_other_pads_calibration() {
        let t = Instant::now();
        let mut st = Motion::default();
        let mut s = GyroSettings {
            mode: 1,
            custom_mask: 0b0011,
            space: 2,
            sensitivity: 1.,
            sensitivity_y: 1.,
            deadzone: 0.,
            tighten: 0.,
            touch_pause: true,
            calibration_request: 0,
            ..Settings::default()
        };
        let a = Some(PadConnection::Hid(10));
        let b = Some(PadConnection::Sdl(11));
        let packet = |ms, held| {
            Some((
                t + Duration::from_millis(ms),
                [0., 0.9, 0.],
                [0., 9.80665, 0.],
                held,
            ))
        };
        for ms in [0, 8, 16] {
            st.poll(
                &s,
                t + Duration::from_millis(ms),
                a,
                packet(ms, false),
                true,
            );
        }
        assert_eq!(st.pending, [0.; 2]); // native camera hasn't taken ownership yet
        st.camera(t + Duration::from_millis(17), 1, true, 1, 1);
        for ms in [24, 32, 40, 48, 56] {
            st.poll(
                &s,
                t + Duration::from_millis(ms),
                a,
                packet(ms, false),
                true,
            );
        }
        assert!(st.pending[0].abs() > 0.0001);
        let tt = t + Duration::from_millis(64);
        st.poll(&s, tt, a, packet(64, true), true);
        assert_eq!(st.camera(tt, 1, true, 1, 2), [0.; 2]);
        s.calibration_request += 1;
        let zero = Some((
            tt + Duration::from_millis(8),
            [0.; 3],
            [0., 9.80665, 0.],
            false,
        ));
        st.poll(&s, tt + Duration::from_millis(8), a, zero, false); // F10 is open: calibration still runs
        assert!(st.calibration.is_some());
        st.poll(&s, tt + Duration::from_millis(8), b, zero, false);
        assert!(st.calibration.is_none());
        assert_eq!(st.pending, [0.; 2]);
        st.poll(&s, tt + Duration::from_secs(1), b, zero, true);
        assert!(st.last.is_none());
    }
    #[test]
    fn ui_calibration_is_bound_before_the_next_controller_poll() {
        let at = Instant::now();
        let mut m = Motion {
            owner: Some(PadConnection::Hid(1)), last: Some(at),
            config: Some((1,0)), ..Default::default()
        };
        m.begin_calibration(1,at);
        assert!(m.calibration.is_some());
        let s = Settings { mode: 1, calibration_request:1, ..Default::default() };
        m.poll(&s, at, Some(PadConnection::Hid(2)), Some((at,[0.;3],[0.,9.8,0.],false)), false);
        assert!(m.calibration.is_none());
    }
    #[test]
    fn calibration_measures_stillness_and_rejects_active_motion() {
        let t = Instant::now();
        let mut c = Calibration::default();
        let g = [0., 9.80665, 0.];
        assert!(c.push(t, [1., 0., 0.], g).is_err());
        let mut result = None;
        for i in 0..=100 {
            result = c
                .push(t + Duration::from_millis(i * 10), [0.01, 0.02, 0.], g)
                .unwrap();
        }
        assert_eq!(result, Some([0.01, 0.02, 0.]));
    }
}
