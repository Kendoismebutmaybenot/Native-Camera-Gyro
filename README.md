# Native Camera Gyro for Cyberpunk 2077

**Version 1.3** (Windows x64; plugin version 1.3.0).

Native Camera Gyro adds physical controller motion to Cyberpunk's own camera. It uses the tested Longshot/Tequila motion math rather than simulating a mouse or virtual right stick. It retains native controller input, PlayStation prompts, haptics and adaptive triggers. The mod does not request controller output effects; SDL3 may send the device-specific reports needed to initialize its motion sensors.

The corresponding source, build headers and license notices are provided here. The release native DLL has SHA-256 `f5e37813599b46fb5d57ee111bee55d0c0873b53d5b01043c2433e80bde05446`. No game files or proprietary assets are distributed. See [BUILD.md](BUILD.md) and [CHANGELOG.md](CHANGELOG.md).

## Features

- Native camera gyro: no mouse or stick emulation. Independent horizontal and vertical sensitivity, deadzone, tightening, calibration, and zoom compensation.
- **ADS sensitivity multiplier**: adjust both gyro axes only while the game reports weapon aiming, 0.1x–3.0x. Default 1.0x keeps your usual sensitivity and zoom response.
- Six motion spaces: **Player**, **World**, **Local yaw**, **Local roll**, **Local yaw + roll**, and **Laser pointer**.
- **Always**, **Only while aiming**, **Only while on foot**, **Off**, and **Custom**. Custom lets you choose on-foot aiming, on-foot free look, in-vehicle aiming, and in-vehicle free look independently. Only while on foot is the default.
- **Flick Stick** with adjustable outer threshold and flick duration.
- **Smooth camera recentering** with a selectable controller binding, including touchpad double-tap on supported controllers.
- Optional SDL3 controller backend with automatic selection and support for mapped sticks/buttons/touchpads where available.
- Native in-game Mod Settings menu; Cyber Engine Tweaks (CET) settings overlay available if Mod Settings is absent.
- Input is gated by the active gameplay camera, menus, focus, calibration, and stale controller reports. Unsupported camera layouts are never forced.

## Installation

1. Install compatible versions of [RED4ext](https://github.com/WopsS/RED4ext) and [Cyber Engine Tweaks](https://github.com/maximegmd/CyberEngineTweaks) for your game patch. For native in-game settings, install [redscript](https://github.com/jac3km4/redscript) and [Mod Settings](https://github.com/jackhumbert/mod_settings/releases) as well. These dependencies are not bundled.
2. In Vortex use **Install From File** with **Native Camera Gyro 1.3.zip**, enable and deploy the mod. If upgrading, disable/remove the old mod package first; existing saved preferences are retained. Manual installation: extract the archive to the Cyberpunk 2077 game root. The archive begins with bin/, red4ext/ and r6/. The source ZIP is not installable.
3. Connect a compatible physical gyro controller via a data-capable USB cable or Bluetooth. Disable other gyro-to-mouse/stick mappings or mods that also control the same camera. The mod does not change Steam Input profiles.
4. Open **Mod Settings > Native Camera Gyro** from the main or pause menu. Enable gyro, choose the activation and other settings, then **Apply**. Older Mod Settings versions may require reopening the page to see dependent settings. To recalibrate, place the pad still, flip **Recalibrate gyro (flip and apply)**, apply and leave it still for at least one second.
5. If Mod Settings is absent, use the CET overlay's Native Camera Gyro window and **Apply and save**. A loaded but incompatible Mod Settings page fails closed rather than silently applying different preferences.

Fresh settings enable Only while on foot, with 2.5 horizontal/vertical gyro sensitivity, a 1.0x ADS sensitivity multiplier, Flick Stick off and touchpad double-tap recentering. Existing enable/disable choices and other saved preferences are respected. The source ZIP is not an installable mod. Uninstall by disabling/removing the mod and redeploying with Vortex; no saved games are modified.

## Gyro settings

**Always** applies while you own a supported free gameplay camera, including supported mounted free-look. **Only while aiming** uses the game's actual aiming state, not merely pressing a trigger, holding the brake or drawing a weapon. **Only while on foot** excludes driving/passenger seats. **Custom** reveals four independent toggles (on-foot aiming, on-foot not aiming, in-vehicle aiming, in-vehicle not aiming); switching presets retains these choices. The default Custom switches are enabled for both on-foot contexts.

Motion sensitivity defaults to 2.5, in 0.1 steps; deadzone defaults to 0.0 and tightening to 1.5. Touch-pause defaults on: a real touchpad contact pauses motion where supported; a physical click alone is not required. Zoom compensation uses the game's camera/scope FOV and angular limits, and the mod does not substitute mouse or stick input for unrecognized views.

## Flick Stick and recenter

**Flick Stick** is off by default. Tilt the right stick to the outer ring to turn toward that direction: right/left 90 degrees, down 180, forward zero, diagonals their corresponding angle. Sweep around the outer ring for continuous angular turning. Gyro remains available for both axes. Adjust **Flick outer threshold** (default 0.90) and **Flick duration** (default 0.10 seconds). Flick is a direct camera angle even while zoomed.

The game otherwise applies ordinary rate-controlled right-stick look. On the exact supported 2.51 executable, the mod masks only the native gamepad CameraX/Y reads while Flick Stick owns the verified on-foot first-person camera. Both the LookInputController and the standard locomotion CameraControl path are guarded; the shared device-camera caller is deliberately not masked. This is an in-process modification, not an executable file replacement. Mouse input, vehicle controls, normal menu inputs and other game actions are not intercepted. When the feature is off, the gate closes, the controller disconnects, or the hook cannot safely verify the executable, normal stick controls remain.

**Recenter camera button** defaults to touchpad double-tap without clicking, on supported hardware. Choose Unbound, L3, R3, a D-pad direction, touchpad click, or touchpad double-tap on supported hardware. Recenter eases the on-foot camera pitch to neutral over about 180 ms; yaw and calibration are unchanged. Deliberate new pitch input interrupts the transition. Bound physical buttons retain their normal game actions, so choose a binding whose ordinary action is acceptable. Double-tap needs two ordinary single-finger taps anywhere on the touchpad, without clicking. Natural finger movement, quick or slightly longer taps and short contact glitches are tolerated; holds, swipes, multiple fingers and interrupted inputs are rejected. Both features only operate in verified on-foot first-person gameplay while the selected gyro activation is active. Other cameras and menus retain ordinary controls.

## Controller backend

**Automatic** (default) prefers the existing direct DualSense/Edge HID path and then an eligible SDL3 controller. No manual controller slot is required. It selects one device at a time, ignores sensorless virtual controllers, and can try the next eligible pad if motion reports stop. The original direct backend is still available as an explicit option.

**SDL3** uses SDL's mapped physical sensor-capable controllers. Both gyro and accelerometer must be exposed. The optional controller slot defaults to 0 (Automatic); numbered slots are for explicit SDL3 selection only. If a DualSense cannot supply full reports to the direct backend, explicitly selecting SDL3 tries SDL's PS5 driver; Automatic fallback leaves that driver off to preserve the original direct path. The archive bundles the official unmodified SDL 3.4.22 runtime under a private filename, with its license. No separate SDL installation is required.

Both backends provide the same motion spaces, sensitivity, Flick Stick, and recentering where the physical mapped controls exist. A missing stick/button/contact leaves the saved choice inactive. Double-tap requires actual touch contacts and a mapped physical click to distinguish a tap from a click. The Mod Settings menu has static options with descriptions; the CET fallback labels unsupported bindings on the currently selected controller. SDL samples current mapped controls, and very short contacts between polls may be missed rather than invented.

**Experimental Steam Deck native HID** is off by default and only effective with explicit SDL3 selection. SDL's Deck driver may temporarily change built-in trackpad/lizard-mode mappings; its watchdog restores lizard mode once the device closes. No Steam Input profiles are altered. Disable the option or restart if it interferes with controls. Deck/Proton sensor access is **not verified**; a virtual XInput controller without exposed sensors, or Proton hiding the physical HID interface, cannot provide gyro. Other non-Sony physical gyro controllers have not been individually playtested.

## Compatibility

- Windows x64, Cyberpunk 2077 2.50 and 2.51 native gyro, subject to the verified runtime/camera signatures. Physical playtesting was on 2.51 with a USB DualSense, both direct HID and SDL3. The 2.50 camera support is based on executable metadata and layout fixtures rather than separate physical gameplay.
- Flick Stick additionally requires the exact verified 2.51 input-hook executable profile. Other builds, including 2.50, retain ordinary stick control and existing gyro rather than force an incompatible hook. Smooth recenter requires a validated on-foot first-person camera.
- The 1.3 playtest confirmed the ADS multiplier and more forgiving touchpad double-tap. The 1.2 playtest confirmed SDL3 motion, smooth recentering and Flick Stick on 2.51. Runtime traces verified the standard FPP CameraControl caller reached the hook and nonzero ordinary stick values became zero. Native, Rust, SDL virtual-controller and Mod Settings/CET regression tests cover the six motion spaces, settings, input ownership, timing, touch gestures, exact camera relay and fallback behavior. Physical Bluetooth gameplay, non-Sony controllers, Steam Deck/Proton, every vehicle camera, and compatibility with every other mod are not verified.
- If troubleshooting, inspect red4ext/logs/NativeCameraGyro.log and the CET scripting log. For detailed temporary held-stick diagnostics, launch the game with environment variable NCG_FLICK_DIAGNOSTICS=1; verbose readback is off by default. This does not alter input settings or change the camera path.

## Distribution

GPL-3.0, subject to the retained third-party licenses. Matching release source is included in **Native Camera Gyro 1.3 - Source.zip**. See [THIRD-PARTY.md](THIRD-PARTY.md). No game files or assets are distributed.
