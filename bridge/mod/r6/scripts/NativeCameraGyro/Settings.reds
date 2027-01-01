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
  public let sensitivityX: Float = 2.0;

  @runtimeProperty("ModSettings.mod", "Native Camera Gyro")
  @runtimeProperty("ModSettings.displayName", "Vertical sensitivity")
  @runtimeProperty("ModSettings.description", "Vertical angular sensitivity.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  @runtimeProperty("ModSettings.min", "0.0")
  @runtimeProperty("ModSettings.max", "10.0")
  @runtimeProperty("ModSettings.step", "0.1")
  public let sensitivityY: Float = 2.0;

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
  @runtimeProperty("ModSettings.description", "Rest a finger on the touchpad to pause motion without clicking it.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  public let touchPause: Bool = true;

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

  public func ReadSpace() -> Int32 {
    let index: Int32 = EnumInt(this.space);
    if index < 0 || index > 5 {
      return 0;
    };
    return index;
  }
}
