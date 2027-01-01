# Credits, origin and licenses

Native Camera Gyro's original integration is provided under GPL-3.0-only. Components retain their original notices. See licenses/GPL-3.0.txt.

- Motion math by the contributors to [Longshot #699](https://git.magicbean.dev/MagicBeanDev/Longshot/pulls/699), ported through Larp More Better and [Tequila #587](https://github.com/recompdev/tequila/pull/587). This port is based on Tequila commit c3c1ada22c3a60334224a98b9f82cba14214a627. Tequila declares GPL-3.0-or-later. The Longshot code credits the yuzu Emulator Project (2020, GPL-2.0-or-later) and Eden Emulator Project (2026, GPL-3.0-or-later). Their notices are retained in gyro_math.rs. The gyro_math.rs and gyro_report.rs sources are unmodified. gyro.rs has been adapted for standalone configuration and focus. Input layout documentation credits Linux hid-playstation and SDL.
- Adapted REDengine camera and related source from [Gyro4All](https://github.com/gfgerard/Gyro4All), revision 9128d7c70126ed92ea052d811179981f5eb01968. Copyright (C) 2026 gfgerard and the Gyro4All contributors. See licenses/Gyro4All-COPYING.md for GPL-3.0-or-later and their section 7 permissions. Modifications use this title only, replace the controller/loader layers, guard unarmed vehicle use by verified mounting and remove stick fallback/nudges. This standalone mod is not the upstream Gyro4All release.
- RED4ext.SDK, f9b8e142ef2c151025190fa0ab8210f3d94429bc, MIT. See licenses/RED4ext-SDK-MIT.txt and licenses/RED4ext-SDK-third-party.txt. Windows system libraries and toolchain runtimes are separate. Neither RED4ext itself nor CET is redistributed.
- GameUI.lua from [cp2077-cet-kit](https://github.com/psiberx/cp2077-cet-kit) f64c837e589ffffc030e79ed0123688eb3091098, MIT, copyright (c) 2021 Pavel Siberx. The license is beside GameUI.lua.

Cyberpunk 2077 and related names belong to their respective owners. This is an unofficial mod.
