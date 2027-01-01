// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Worker owns a single shared read-only Sony HID handle. Repeated starts/stops
// are safe. Start and stop on normal plugin lifecycle events, NOT from DllMain.
// The process terminates its threads automatically on process shutdown.
// Stop before dynamic unload, and without holding any motion/settings lock.
void sensor_start();
void sensor_stop();
unsigned char sensor_health();
// Enumerate possible physical DualSense paths only; do not open devices.
bool sensor_present_hint() noexcept;
