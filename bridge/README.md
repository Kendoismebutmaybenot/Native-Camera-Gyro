# Cyberpunk native state bridge

This component links into NativeCameraGyro.dll and is loaded by RED4ext. It registers uniquely named native scripting functions that Cyber Engine Tweaks discovers via its RTTI mapper. No process-wide input replacement is installed. The CET script posts current game state and INI configuration; only RED4ext's Running callback invokes the camera adapter. Missing, expired (100ms), unsupported, or recognized inactive states fail closed.

Supported executable version tuples: 3.0.88.46235 (Cyberpunk 2.50, GOG) and 3.0.88.65183 (Cyberpunk 2.51). The loader metadata and plugin Load both check allowlisted file versions. No unsupported version is claimed.

The real menu is declared in bridge/mod/r6/scripts/NativeCameraGyro/Settings.reds through the supported Mod Settings runtime properties. Fresh settings enable OnFoot (enum numeric zero); the native internal core still starts Off and is activated only after validated settings. The independent enable toggle is persisted. On Start, the script class exists only with ModSettingsModule present. Its RegisterListenerToClass object receives accepted persisted fields (not uncommitted changes); CET polls it every 0.1 s, translates to the exact prior config, and submits only on changes. A loaded-but-unavailable menu fails closed. A calibration switch flip after initial registration triggers one calibration; stored values alone never trigger recalibration at startup. The native menu is canonical whenever installed, and CET only exposes its previous editable settings UI if the framework is absent. No global Apply calls or direct writes to the framework's user.ini.

State inputs: Game.GetAllBlackboardDefs() (the reflected instance, not a nonexistent Lua global), actual local PlayerStateMachine UpperBody state (Aim=6, not a trigger/button press), vehicle state/mount board and mounted vehicle object, menu/photo/braindance blackboards, GameUI observed session and contexts. Unknown state, loading, detach, restricted scene, transitions, wheel/quickhack/scanner/device overlays, and lost heartbeat disable motion. The engine camera adapter still validates the live target. The scripted assertions cover mock game states and the real Lua entry point; these do not substitute for an in-game test of the native game-state and camera integration.

Build: MSVC x64 C++20, include RED4ext.SDK/include, link version.lib. No static SDK library required (header-only). See repository build instructions for the main DLL.

Dependencies:
- RED4ext SDK, MIT, commit f9b8e142ef2c151025190fa0ab8210f3d94429bc (https://github.com/WopsS/RED4ext.SDK). Its license and third-party notices accompany the source distribution.
- GameUI.lua MIT (copyright Pavel Siberx), unmodified from cp2077-cet-kit commit f64c837e589ffffc030e79ed0123688eb3091098 (https://github.com/psiberx/cp2077-cet-kit), with MIT notice alongside.
- Runtime: compatible official RED4ext and Cyber Engine Tweaks must already be installed. The native menu uses optional redscript and Mod Settings 0.2.28+ (compatible builds). Not bundled or replaced.
- Optional mocked Lua test: install lupa==2.9 in a separate virtual environment and run python test_bridge.py.

Native camera, sensor data, mathematical filtering, and exact gameplay directions are handled elsewhere in the source; they do not depend on Lua tick duration.
The Running callback returns false, as required by the actual RED4ext StateSystem::Run implementation: true erases the callback even for RunningState, whose return is ignored by the game lifecycle. The original game log showed one startup and one OnExit update, with no continuous camera ticks. tests/bridge-lifecycle.cpp links the same native bridge and simulates the loader's removal rule across delayed startup, 4096 gameplay/state transitions, a stale and recovered heartbeat, and OnExit. No game memory is used by that test.
