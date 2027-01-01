# Building the package (Windows x64)
Use Visual Studio 2022 Build Tools with Desktop development with C++ and a Windows 10/11 SDK, CMake 3.23+, Rust 1.88+ x86_64-pc-windows-msvc (reference build 1.100.1), Windows PowerShell, and Python 3. No game executable, controller, network download, or private directory is needed to build. The corresponding Rust, camera, bridge and sensor source, RED4ext SDK headers/vendor headers, and runtime scripts accompany this archive.

From an extracted copy, in PowerShell:

    cmake -S . -B ..\gyro-build -G "Visual Studio 17 2022" -A x64
    cmake --build ..\gyro-build --config Release --parallel
    ctest --test-dir ..\gyro-build -C Release --output-on-failure
    $env:CARGO_TARGET_DIR = (Resolve-Path ..\gyro-build).Path + '\test-core'
    cargo test --locked --offline --manifest-path core\Cargo.toml -- --test-threads=1
    python package.py ..\gyro-build ..\gyro-dist

Deploy only Native Camera Gyro 1.1.zip. Native Camera Gyro 1.1 - Source.zip is the matching corresponding source release, not an installable mod. The optional Lua harness requires lupa==2.9 in a separate Python virtual environment and runs with python bridge/test_bridge.py. The optional gyro-build\Release\physical_core.exe test reads one connected stationary DualSense/Edge, calibrates it, then closes the shared read handle. It does not start Cyberpunk.

Tests include a synthetic in-process camera and an unsupported-host loader check. They do not attest to in-game rendering, controller output, or vehicle behavior. See README.md for the in-game checklist.

For CET API compatibility, tests/api-verification.reds is a compile-only probe of the actual blackboard and player signatures used by the Lua gate. To reproduce, copy the game version's vanilla final.redscripts into an isolated r6/cache directory and its scc.exe and scc_lib.dll into the isolated engine/tools directory. Place the probe and bridge/mod/r6/scripts/NativeCameraGyro/Settings.reds under the isolated r6/scripts directory. Compile with scc.exe -compile <isolated-r6-scripts> -customCacheDir <isolated-r6-cache> -outputCacheFile <separate-output>. Repeat with the matching Mod Settings module.reds and packed.reds present in the isolated scripts. Do not compile these probes into the actual game or redistribute game files. Verified with real 2.51 game definitions and Mod Settings 0.2.39, also without the optional Mod Settings module.
