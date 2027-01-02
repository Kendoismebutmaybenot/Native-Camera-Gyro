// SPDX-License-Identifier: GPL-3.0-only
// Integration uses Mod Settings' public runtime-property API.
@if(ModuleExists("ModSettingsModule"))
public enum NCGAimMode {
  OnFoot = 0,
  Always = 1,
  Aiming = 2,
  Custom = 3
}

@if(ModuleExists("ModSettingsModule"))
public enum NCGMotionSpace {
  Player = 0,
  World = 1,
  LocalYaw = 2,
  LocalRoll = 3,
  LocalYawRoll = 4,
  LaserPointer = 5
}

@if(ModuleExists("ModSettingsModule"))
public enum NCGRecenterButton {
  Unbound = 0,
  L3 = 1,
  R3 = 2,
  Touchpad = 3,
  DpadUp = 4,
  DpadRight = 5,
  DpadDown = 6,
  DpadLeft = 7,
  TouchpadDoubleTap = 8
}

@if(ModuleExists("ModSettingsModule"))
public enum NCGSensorBackend {
  Auto = 0,
  DirectHID = 1,
  SDL3 = 2
}

@if(ModuleExists("ModSettingsModule"))
public class NativeCameraGyroMenuSettings {
  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Enable gyro")
  @runtimeProperty("ModSettings.description", "Use the physical controller to turn the camera. Off leaves normal controls unchanged.")
  public let enabled: Bool = true;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Gyro activation")
  @runtimeProperty("ModSettings.description", "Choose when physical motion turns the gameplay camera.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.displayValues.Always", "Always")
  @runtimeProperty("ModSettings.displayValues.Aiming", "Only while aiming")
  @runtimeProperty("ModSettings.displayValues.OnFoot", "Only while on foot")
  @runtimeProperty("ModSettings.displayValues.Custom", "Custom")
  public let activation: NCGAimMode = NCGAimMode.OnFoot;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "On foot: aiming")
  @runtimeProperty("ModSettings.description", "Enable gyro while on foot and in the game's aiming state.")
  @runtimeProperty("ModSettings.dependency", "activation=Custom")
  public let customFootAim: Bool = true;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "On foot: not aiming")
  @runtimeProperty("ModSettings.description", "Enable gyro while on foot in ordinary gameplay, without aiming.")
  @runtimeProperty("ModSettings.dependency", "activation=Custom")
  public let customFootFree: Bool = true;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "In vehicle: aiming")
  @runtimeProperty("ModSettings.description", "Enable gyro while mounted and in the game's aiming state. Holding the brake alone does not count.")
  @runtimeProperty("ModSettings.dependency", "activation=Custom")
  public let customVehicleAim: Bool = false;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "In vehicle: not aiming")
  @runtimeProperty("ModSettings.description", "Enable gyro for mounted free-look without aiming.")
  @runtimeProperty("ModSettings.dependency", "activation=Custom")
  public let customVehicleFree: Bool = false;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Gyro backend")
  @runtimeProperty("ModSettings.description", "Automatic prefers the direct DualSense/Edge HID backend, then selects an eligible physical SDL3 controller. SDL3 requires gyro and accelerometer access. Automatic ignores a saved numbered slot; choose SDL3 explicitly for a specific controller. A virtual Steam Input/XInput pad may hide sensors.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.displayValues.Auto", "Automatic")
  @runtimeProperty("ModSettings.displayValues.DirectHID", "Direct DualSense HID")
  @runtimeProperty("ModSettings.displayValues.SDL3", "SDL3")
  public let backend: NCGSensorBackend = NCGSensorBackend.Auto;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "SDL3 controller slot")
  @runtimeProperty("ModSettings.description", "0 selects the first eligible physical SDL3 controller automatically. Numbered slots select a specific eligible controller in this session; see the mod log for the list. Saved choices are retained when changing backend.")
  @runtimeProperty("ModSettings.dependency", "backend=SDL3")
  @runtimeProperty("ModSettings.min", "0")
  @runtimeProperty("ModSettings.max", "8")
  @runtimeProperty("ModSettings.step", "1")
  public let sdlSlot: Int32 = 0;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Experimental Steam Deck native HID")
  @runtimeProperty("ModSettings.description", "Off by default. Opt in only for Steam Deck built-in sensors when SDL3 can access the physical device. SDL may temporarily change trackpad/lizard-mode behaviour; its watchdog re-enables lizard mode when closed. Can conflict with Steam Input. Disable or restart if controls are affected.")
  @runtimeProperty("ModSettings.dependency", "backend=SDL3")
  public let steamDeckHid: Bool = false;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Motion space")
  @runtimeProperty("ModSettings.description", "Choose how controller rotations are mapped to camera yaw and pitch.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.displayValues.Player", "Player")
  @runtimeProperty("ModSettings.displayValues.World", "World")
  @runtimeProperty("ModSettings.displayValues.LocalYaw", "Local yaw")
  @runtimeProperty("ModSettings.displayValues.LocalRoll", "Local roll")
  @runtimeProperty("ModSettings.displayValues.LocalYawRoll", "Local yaw + roll")
  @runtimeProperty("ModSettings.displayValues.LaserPointer", "Laser pointer")
  public let space: NCGMotionSpace = NCGMotionSpace.Player;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Horizontal sensitivity")
  @runtimeProperty("ModSettings.description", "Horizontal angular sensitivity. 1.0 represents one-to-one motion before camera FOV adaptation.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.min", "0.0")
  @runtimeProperty("ModSettings.max", "10.0")
  @runtimeProperty("ModSettings.step", "0.1")
  public let sensitivityX: Float = 2.5;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Vertical sensitivity")
  @runtimeProperty("ModSettings.description", "Vertical angular sensitivity.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.min", "0.0")
  @runtimeProperty("ModSettings.max", "10.0")
  @runtimeProperty("ModSettings.step", "0.1")
  public let sensitivityY: Float = 2.5;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "ADS sensitivity multiplier")
  @runtimeProperty("ModSettings.description", "Scales horizontal and vertical gyro only while aiming a weapon, including in vehicles when allowed. 1.0 keeps your usual sensitivity and zoom response.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.min", "0.1")
  @runtimeProperty("ModSettings.max", "3.0")
  @runtimeProperty("ModSettings.step", "0.1")
  public let adsMultiplier: Float = 1.0;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Deadzone")
  @runtimeProperty("ModSettings.description", "Discard small gyro movement. Higher values remove finer movement.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.min", "0.0")
  @runtimeProperty("ModSettings.max", "10.0")
  @runtimeProperty("ModSettings.step", "0.25")
  public let deadzone: Float = 0.0;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Tightening")
  @runtimeProperty("ModSettings.description", "Gradually reduce very small movements without a hard cutoff.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.min", "0.0")
  @runtimeProperty("ModSettings.max", "10.0")
  @runtimeProperty("ModSettings.step", "0.25")
  public let tightening: Float = 1.5;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Pause on touchpad contact")
  @runtimeProperty("ModSettings.description", "Rest a finger on a touchpad that reports physical contacts to pause motion without clicking it. If the selected controller has no contact sensor, motion is unchanged and the setting is retained.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  public let touchPause: Bool = true;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Flick Stick")
  @runtimeProperty("ModSettings.description", "Use both mapped right-stick axes on a supported controller to turn directly toward an angle on foot while gyro is active. Aim vertically using gyro. Missing axes or an unsupported camera leave normal controls unchanged; the setting is retained. Vehicle controls stay normal.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  public let flickStick: Bool = false;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Flick outer threshold")
  @runtimeProperty("ModSettings.description", "How far the stick must be tilted to begin a flick or sweep. 0.90 is 90% of full deflection.")
  @runtimeProperty("ModSettings.dependency", "flickStick")
  @runtimeProperty("ModSettings.min", "0.50")
  @runtimeProperty("ModSettings.max", "0.95")
  @runtimeProperty("ModSettings.step", "0.05")
  public let flickThreshold: Float = 0.90;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Flick duration (seconds)")
  @runtimeProperty("ModSettings.description", "Time for the initial angular turn; circular stick sweeps remain continuous.")
  @runtimeProperty("ModSettings.dependency", "flickStick")
  @runtimeProperty("ModSettings.min", "0.05")
  @runtimeProperty("ModSettings.max", "0.25")
  @runtimeProperty("ModSettings.step", "0.01")
  public let flickDuration: Float = 0.10;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Recenter camera button")
  @runtimeProperty("ModSettings.description", "Smoothly level camera pitch on foot using the selected controller button. Unsupported bindings remain saved but inactive. Physical buttons keep their normal action; touchpad double-tap needs physical contacts, not just a click. Deliberate pitch input interrupts recentering; yaw is unchanged.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.displayValues.Unbound", "Unbound")
  @runtimeProperty("ModSettings.displayValues.L3", "L3")
  @runtimeProperty("ModSettings.displayValues.R3", "R3")
  @runtimeProperty("ModSettings.displayValues.Touchpad", "Touchpad click")
  @runtimeProperty("ModSettings.displayValues.DpadUp", "D-pad Up")
  @runtimeProperty("ModSettings.displayValues.DpadRight", "D-pad Right")
  @runtimeProperty("ModSettings.displayValues.DpadDown", "D-pad Down")
  @runtimeProperty("ModSettings.displayValues.DpadLeft", "D-pad Left")
  @runtimeProperty("ModSettings.displayValues.TouchpadDoubleTap", "Touchpad double-tap (no click)")
  public let recenterButton: NCGRecenterButton = NCGRecenterButton.TouchpadDoubleTap;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Recalibrate gyro (flip and apply)")
  @runtimeProperty("ModSettings.description", "Change this switch in either direction, then Apply. Set the controller down and keep it still for at least one second. The switch position itself has no effect.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  public let calibration: Bool = false;

  public func Bind() -> Bool {
    let mods: array<CName> = ModSettings.GetMods();
    let i: Int32 = 0;
    while i < ArraySize(mods) {
      if Equals(mods[i], n"Native Camera Gyro") {
        ModSettings.RegisterListenerToClass(this);
        return true;
      };
      i += 1;
    };
    return false;
  }

  public func Unbind() {
    ModSettings.UnregisterListenerToClass(this);
  }

  public func ReadActivation() -> Int32 {
    if !this.enabled {
      return 0;
    };
    // The framework can supply zero for an old empty enum value.
    // Do not confuse zero with our native Off mode: Off is the separate switch.
    if Equals(this.activation, NCGAimMode.Always) {
      return 1;
    };
    if Equals(this.activation, NCGAimMode.Aiming) {
      return 2;
    };
    if Equals(this.activation, NCGAimMode.Custom) {
      return 4;
    };
    return 3;
  }

  public func ReadBackend() -> Int32 {
    let index: Int32 = EnumInt(this.backend);
    if index < 0 || index > 2 {
      return 0;
    };
    return index;
  }

  public func ReadRecenter() -> Int32 {
    let index: Int32 = EnumInt(this.recenterButton);
    if index < 0 || index > 8 {
      return 0;
    };
    return index;
  }

  public func ReadSpace() -> Int32 {
    let index: Int32 = EnumInt(this.space);
    if index < 0 || index > 5 {
      return 0;
    };
    return index;
  }
}
