// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gfgerard and the Gyro4All contributors
// Additional permissions under GNU GPL version 3 section 7: see COPYING.md

#pragma once
#include <cstdint>
// The REDengine module (engines/redEngine/), for src/engine_registry.cpp.
namespace gyro4all {
class Engine;
namespace red {
Engine& engine();
uintptr_t camera_identity();
// Diagnostic read of already validated on-foot pitch and body heading.
bool diagnostic_angles(double& pitch,double& yaw);
void mounted(bool);
void reset_scene();
void close();
}  // namespace red
}  // namespace gyro4all
