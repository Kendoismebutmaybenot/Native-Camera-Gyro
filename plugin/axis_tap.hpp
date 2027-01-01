// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
namespace ncg::camera_axes {
// Call install during RED4ext startup, before player controller updates.
// This version profile is intentionally limited to the verified 2.51 build.
bool install() noexcept;
bool available() noexcept;
struct AxisDiagnostics {
    uint64_t total=0,matched=0,nonzero=0,masked_nonzero=0;
    float last_before=0.f,last_after=0.f;
};
struct Diagnostics { AxisDiagnostics x,y,fpp_x,fpp_y; bool suppressed=false; };
// Approximate cumulative snapshots; individual counts and raw float bits
// are atomic, no synchronization or callbacks in the game read sites.
Diagnostics diagnostics() noexcept;
// Atomic pass-through/suppress switch; false leaves original native stick behavior.
void set_suppressed(bool enable) noexcept;
// Clears suppression. Relay allocation survives until process exit so unloading
// the mod never leaves a native jump into unloaded DLL code.
void close() noexcept;
}
