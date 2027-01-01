# Changelog

## 1.2

- Added optional Flick Stick: directional flicks, continuous outer-ring sweeping, adjustable outer threshold and flick duration. The verified Cyberpunk 2.51 native on-foot camera masks ordinary right-stick look while Flick Stick is active, preventing double input.
- Added smooth pitch recentering (approximately 180 ms); choose L3, R3, D-pad directions, touchpad click or touchpad double-tap without click where supported. Yaw and gyro calibration are unchanged.
- Added SDL3 gyro backend alongside direct DualSense/Edge HID. Automatic selects an eligible sensor controller, with optional explicit backend/slot selection.
- Flick Stick and recenter work with both backends when the relevant controls are available. Unsupported controls remain inactive without clearing saved choices.
- Added experimental built-in Steam Deck HID opt-in, off by default (physical Deck/Proton compatibility unverified).
- Preserved the existing six motion spaces, Custom activation options, settings and native gyro behavior. Flick Stick remains off and recenter unbound by default.

## 1.1

- Added Custom activation with independently configurable gyro while aiming/not aiming on foot and while aiming/not aiming in a vehicle.
- The in-game Mod Settings and CET fallback reveal Custom options when selected.
- Retained all existing activation presets, settings, and native camera response.

## 1.0

- Initial native camera gyro release with six motion spaces, configurable sensitivity and activation, touch pause, calibration and Mod Settings integration.
