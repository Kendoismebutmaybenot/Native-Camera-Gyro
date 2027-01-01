// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Call all functions on the RED4ext Running/game thread, never from DllMain.
// Slot 0 auto; 1..8 are eligible SDL gamepads in ascending instance-ID order.
// Stop direct HID before starting SDL and vice versa.
void sdl_start(unsigned slot,bool explicit_sdl,bool experimental_deck);
void sdl_poll();
void sdl_stop();
// 0 off, 1 searching/no coherent sensor reports, 2 active, 3 unavailable.
unsigned char sdl_health();
