# Building the package (Windows x64)
Use Visual Studio 2022 Build Tools with Desktop development with C++ and a Windows 10/11 SDK, CMake 3.23+, Rust 1.88+ x86_64-pc-windows-msvc (reference build 1.100.1), Windows PowerShell, and Python 3. No game executable, controller, or private directory is needed to build. The separately pinned SDL3 runtime is required for packaging and the isolated virtual sensor test. The corresponding Rust, camera, bridge and sensor source, RED4ext SDK headers/vendor headers, and runtime scripts accompany this archive.

From https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22 obtain the official SDL3-3.4.22-win32-x64.zip. Its SHA-256 is 274a51d063f1e66dc4a529af80e52e5f9de382be3f045b84f0560d76b277f417. Extract SDL3.dll and save it unchanged as vendor/SDL3/NativeCameraGyro.SDL3.dll. The expected DLL SHA-256 is 6cffcf8abea2d0368ac7685e1e9bdf02a4f8d02bc33f623801f5898de70c9aa1; configuration and packaging reject other bytes. The exact SDL headers are included; see vendor/SDL3/SDL3-PIN.md and licenses/SDL3.txt.

From an extracted copy, in PowerShell:

    cmake -S . -B ..\gyro-build -G "Visual Studio 17 2022" -A x64
    cmake --build ..\gyro-build --config Release --parallel
    ctest --test-dir ..\gyro-build -C Release --output-on-failure
    $env:CARGO_TARGET_DIR = (Resolve-Path ..\gyro-build).Path + '\test-core'
    cargo test --locked --offline --manifest-path core\Cargo.toml -- --test-threads=1
    python package.py ..\gyro-build ..\gyro-dist

Deploy only Native Camera Gyro 1.3.zip. Native Camera Gyro 1.3 - Source.zip is the matching corresponding source release, not an installable mod. The optional Lua harness requires lupa==2.9 in a separate Python virtual environment and runs with python bridge/test_bridge.py. The optional gyro-build\Release\physical_core.exe test reads one connected stationary DualSense/Edge, calibrates it, then closes the shared read handle. It does not start Cyberpunk.

Tests include a synthetic in-process camera and an unsupported-host loader check. They do not attest to in-game rendering, controller output, or vehicle behavior. See README.md for compatibility and usage.

For CET API compatibility, tests/api-verification.reds is a compile-only probe of the actual blackboard and player signatures used by the Lua gate. To reproduce, copy the game version's vanilla final.redscripts into an isolated r6/cache directory and its scc.exe and scc_lib.dll into the isolated engine/tools directory. Place the probe and bridge/mod/r6/scripts/NativeCameraGyro/{Settings,FlickInput}.reds under the isolated r6/scripts directory. Compile with scc.exe -compile <isolated-r6-scripts> -customCacheDir <isolated-r6-cache> -outputCacheFile <separate-output>. Repeat with the matching Mod Settings module.reds and packed.reds present in the isolated scripts. Do not compile these probes into the actual game or redistribute game files. Verified with real 2.51 game definitions and Mod Settings 0.2.39, also without the optional Mod Settings module.

Flick Stick was physically confirmed on 2.51 using the exact dual native look-axis relay; the release retains that relay and input logic. Extra held-stick diagnostics are disabled by default (launch with NCG_FLICK_DIAGNOSTICS=1 for troubleshooting). The additional on-foot CameraControl path is guarded by its exact caller; the shared device-camera call is not suppressed. The isolated native relay fixture verifies exact profile rejection, adjacent input preservation, executed axis loads with pass-through and suppress masks, and safe conflict fallback. The smooth pitch recenter fixture verifies 30/60/120/240 FPS easing and cancellation. The fixture tests validate the angle math, report parser, preset gates, and actual on-foot camera pitch writer without touching a live game.

The SDL virtual fixture disables physical driver discovery before initializing the private runtime and exercises the genuine SDL virtual joystick/sensor, mapped stick, button and touch APIs. It also verifies sensorless-controller rejection, automatic failover, disconnect and explicit selection. Sensor sample timestamps preserve spacing when events arrive in a batch; Rust tests cover the same core six motion spaces, ownership handoff, SDL capabilities and normalized controls, touch double-tap, and stale/gap rejection. No Steam Deck hardware compatibility is implied.
