#!/usr/bin/env python3
"""Run the real CET mod entry point with mocked blackboards and UI.
Install lupa 2.9 into a separate virtual environment, then run this script.
No game, device, or real saved settings are touched."""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
from lupa import LuaRuntime
path=Path(__file__).resolve().parent/"mod"/"bin"/"x64"/"plugins"/"cyber_engine_tweaks"/"mods"/"NativeCameraGyro"/"init.lua"
lua=LuaRuntime(unpack_returned_tuples=True)
lua.execute(r'''
events={}
calls={}
config=""
mode=-1
status=0
calibrations=0
state={menu=false, scene=1, mounted=false, vehicle=0, aim=0, photo=false, braindance=false, dead=false, attached=true, missing=false, shard=false, tutorial=false, default=true,context=0,validVehicleContext=false}
package.preload["GameUI"]=function()
  return {Observe=function()end, IsDefault=function()return state.default end,
  IsShard=function()return state.shard end, IsTutorial=function()return state.tutorial end,
  GetState=function()return {isDefault=state.validVehicleContext,isVehicle=state.mounted,context={value=state.context}} end}
end
function registerForEvent(n,fn) events[n]=fn end
function NCG_Mode() return mode end
nativeMod=false
function NCG_HasModSettings() return nativeMod end
function NCG_SetState(a,b,c) last={a,b,c}; table.insert(calls,last) end
function NCG_Config(v) config=v end
function NCG_Status() return status end
function NCG_Calibrate() calibrations=calibrations+1 end
local boardDefs={UI_System={IsInMenu="menu"}, PlayerStateMachine={SceneTier="scene",Vehicle="vehicle",UpperBody="aim"},
UI_ActiveVehicleData={IsPlayerMounted="mounted"},PhotoMode={IsActive="photo"},Braindance={IsActive="braindance"}}
board={GetBool=function(self,key)return state[key] end,GetInt=function(self,key)return state[key] end}
system={Get=function(self,key)if state.missing then return nil end return board end,GetLocalInstanced=function(self,a,b)return board end}
player={IsDead=function()return state.dead end, IsAttached=function()return state.attached end,GetEntityID=function()return 1 end}
Game={GetPlayer=function()return player end, GetAllBlackboardDefs=function()if state.defsMissing then return nil end return boardDefs end, GetBlackboardSystem=function()return system end,GetMountedVehicle=function()if state.mountObject then return {} end end}
''')
checks=0
def tick(expected):
    global checks
    lua.eval("events.onUpdate")()
    got=tuple(lua.globals().last[i] for i in range(1,4))
    assert got==expected,(got,expected)
    checks+=1
cwd=Path.cwd()
with TemporaryDirectory() as d:
    os.chdir(d)
    settings=Path("settings.ini")
    # Fresh user defaults to on-foot; the internal backend starts disabled until config arrives.
    assert lua.globals().blackboardDefs is None
    lua.globals().mode=0
    lua.execute(path.read_text(encoding="utf-8-sig"))
    lua.eval("events.onInit")()
    assert "gyro_activation=on_foot\n" in lua.globals().config
    tick((True,False,True))
    assert "gyro_custom_on_foot_aiming=on" in lua.globals().config
    assert "gyro_custom_on_foot_not_aiming=on" in lua.globals().config
    assert "gyro_custom_vehicle_aiming=off" in lua.globals().config
    assert "gyro_custom_vehicle_not_aiming=off" in lua.globals().config
    # Reload with aiming enabled, quarter-steps and precise one-tenth sensitivity.
    settings.write_text("[controller]\ngyro_activation=aiming\ngyro_space=laser\ngyro_sensitivity_x=2.34\ngyro_deadzone=0.75\ngyro_tightening=1.25\ngyro_touch_pause=off\n")
    lua.eval("events.onInit")()
    assert "gyro_space=laser_pointer" in lua.globals().config
    assert "gyro_sensitivity_x=2.3" in lua.globals().config
    assert "gyro_deadzone=0.750" in lua.globals().config
    assert "gyro_tightening=1.250" in lua.globals().config
    assert "gyro_touch_pause=off" in lua.globals().config
    tick((True,False,True))
    lua.globals().state.aim=6; tick((True,True,True))
    for key,bad in [("menu",True),("scene",3),("photo",True),("braindance",True),("dead",True),("attached",False),("missing",True),("defsMissing",True),("shard",True),("tutorial",True),("default",False)]:
        old=lua.globals().state[key]
        lua.globals().state[key]=bad; tick((False,False,False))
        lua.globals().state[key]=old; tick((True,True,True))
    lua.globals().state.vehicle=1; lua.globals().state.mounted=True; tick((True,True,False))
    lua.globals().state.aim=0; tick((True,False,False))
    lua.globals().state.vehicle=3; tick((True,False,False))
    for v in (2,5,6):
        lua.globals().state.vehicle=v; tick((True,False,False))
    for v in (4,7,-1,12):
        lua.globals().state.vehicle=v; tick((False,False,False))
    # VehicleMounted and VehicleRace contexts are ordinary free-look. The
    # original IsDefault() predicate itself excludes them. Menus and UI
    # overlays remain blocked even in vehicles.
    lua.globals().state.vehicle=1; lua.globals().state.mounted=True
    lua.globals().state.default=False; lua.globals().state.validVehicleContext=True
    for context in (6,9):
        lua.globals().state.context=context; tick((True,False,False))
        lua.globals().state.menu=True; tick((False,False,False))
        lua.globals().state.menu=False
    for context in (1,2,3,4,5,7,8,10):
        lua.globals().state.context=context; tick((False,False,False))
    lua.globals().state.validVehicleContext=False; lua.globals().state.default=True
    lua.globals().state.vehicle=0; lua.globals().state.mounted=False; lua.globals().state.mountObject=True
    tick((True,False,False))
    lua.globals().state.mountObject=False; tick((True,False,True))
    lua.eval("events.onOverlayOpen")()
    tick((False,False,False))
    lua.eval("events.onOverlayClose")()
    tick((True,False,True))
    lua.eval("events.onShutdown")()
    assert not lua.globals().last[1]
    lua.globals().player=None
    lua.eval("events.onInit")()
    tick((False,False,False))
    # Exercise the actual overlay settings callback and persistence roundtrip.
    lua.execute("""
    selected={["Gyro activation"]="Always",["Motion space"]="Local yaw + roll"}
    input={["Horizontal sensitivity"]=4.14,["Deadzone"]=0.75,["Tightening"]=1.25}
    buttons={["Apply and save"]=true}
    ImGui={Begin=function()return true end,End=function()end,TextWrapped=function()end,
      BeginCombo=function(label,name)combo=label;return selected[label]~=nil end,
      EndCombo=function()end,Selectable=function(name,current)return selected[combo]==name end,
      InputFloat=function(label,value,step,fast,format)
        if label:find("sensitivity") then assert(step==0.1) end
        if input[label] then return input[label],true end
        return value,false
      end,
      Checkbox=function(label,value)return false,true end,
      Button=function(label)return buttons[label] or false end}
    """)
    lua.eval("events.onOverlayOpen")()
    lua.eval("events.onDraw")()
    saved=settings.read_text()
    assert "gyro_activation=always" in saved and "gyro_space=local_yaw_roll" in saved
    assert "gyro_sensitivity_x=4.1" in saved and "gyro_deadzone=0.750" in saved
    assert "gyro_tightening=1.250" in saved and "gyro_touch_pause=off" in saved
    lua.execute('selected={}; input={}; buttons={["Recalibrate gyro"]=true}; ImGui.Checkbox=function(l,v)return v,false end')
    lua.eval("events.onDraw")()
    assert lua.globals().calibrations==1
    # Four independent switches are visible only for Custom in the fallback.
    lua.execute("""
    seen={}; buttons={["Apply and save"]=true}
    selected={["Gyro activation"]="Custom"}
    ImGui.Checkbox=function(label,value)
      seen[label]=true
      local wanted={["On foot: aiming"]=false,["On foot: not aiming"]=false,
                    ["In vehicle: aiming"]=true,["In vehicle: not aiming"]=false}
      if wanted[label]~=nil then return wanted[label],value~=wanted[label] end
      return value,false
    end
    """)
    lua.eval("events.onDraw")()
    saved=settings.read_text()
    labels=["On foot: aiming","On foot: not aiming","In vehicle: aiming","In vehicle: not aiming"]
    assert all(lua.globals().seen[label] for label in labels)
    assert "gyro_activation=custom" in saved
    assert "gyro_custom_on_foot_aiming=off" in saved and "gyro_custom_on_foot_not_aiming=off" in saved
    assert "gyro_custom_vehicle_aiming=on" in saved and "gyro_custom_vehicle_not_aiming=off" in saved
    # Switching away hides these four options without losing their values.
    lua.execute('seen={}; selected={["Gyro activation"]="Always"}')
    lua.eval("events.onDraw")()
    assert not any(lua.globals().seen[label] for label in labels)
    assert "gyro_custom_vehicle_aiming=on" in settings.read_text()
    lua.eval("events.onOverlayClose")()
    tick((False,False,False)) # no player
    lua.eval("events.onInit")()
    assert "gyro_activation=always" in lua.globals().config
    assert "gyro_sensitivity_x=4.1" in lua.globals().config
    assert "gyro_custom_vehicle_aiming=on" in lua.globals().config
    menu=Path(__file__).resolve().parent/"mod"/"r6"/"scripts"/"NativeCameraGyro"/"Settings.reds"
    script=menu.read_text(encoding="utf-8")
    assert "OnFoot = 0" in script and "Always = 1" in script and "Aiming = 2" in script
    assert "public let enabled: Bool = true;" in script
    assert "public let activation: NCGAimMode = NCGAimMode.OnFoot;" in script
    assert "return 3;" in script and "return EnumInt(this.activation);" not in script
    assert "Custom = 3" in script and "return 4;" in script
    assert script.count('ModSettings.dependency", "activation=Custom"')==4
    # Use actual entry point with a listener modeling the public API: Bind receives
    # only accepted values, whose updates occur after Apply. No legacy INI is read.
    lua.execute("""
    nativeMod=true; modReady=false; unbound=0
    native={enabled=false,activity=1,space=0,sensitivityX=2.0,sensitivityY=2.0,deadzone=0,tightening=1.5,touchPause=true,calibration=true,customFootAim=true,customFootFree=true,customVehicleAim=false,customVehicleFree=false}
    function native:Bind() return modReady end
    function native:Unbind() unbound=unbound+1 end
    function native:ReadActivation() return self.enabled and self.activity or 0 end
    function native:ReadSpace() return self.space end
    function NewObject(name) assert(name=="NativeCameraGyroMenuSettings"); return native end
    player={IsDead=function()return state.dead end, IsAttached=function()return state.attached end,GetEntityID=function()return 1 end}
    ImGui.Begin=function()error("Native menu must not draw CET editing controls")end
    """)
    lua.eval("events.onInit")()
    # The DLL can be loaded before the script class; it must not activate.
    lua.eval("events.onUpdate")(0.2)
    assert "gyro_activation=off" in lua.globals().config
    assert not lua.globals().last[1]
    lua.globals().modReady=True
    lua.eval("events.onUpdate")(0.2)
    assert not lua.globals().last[1]
    assert lua.globals().calibrations==1 # no triggering from the persisted switch on startup
    legacy=settings.read_bytes()
    cfg=lua.globals().native
    cfg.enabled=True
    for activation,name in [(1,"always"),(2,"aiming"),(3,"on_foot")]:
        cfg.activity=activation
        for sp,n in enumerate(["player","world","local_yaw","local_roll","local_yaw_roll","laser_pointer"]):
            cfg.space=sp
            lua.eval("events.onUpdate")(0.2)
            current=lua.globals().config
            assert f"gyro_activation={name}\n" in current
            assert f"gyro_space={n}\n" in current
            checks+=1
    # The native settings listener exports every possible combination, with
    # no INI overwrite or accidental loss when another preset is selected.
    flag_names=["customFootAim","customFootFree","customVehicleAim","customVehicleFree"]
    keys=["gyro_custom_on_foot_aiming","gyro_custom_on_foot_not_aiming","gyro_custom_vehicle_aiming","gyro_custom_vehicle_not_aiming"]
    for mask in range(16):
        cfg.activity=4
        for i,k in enumerate(flag_names): cfg[k]=bool(mask&(1<<i))
        lua.eval("events.onUpdate")(0.2)
        current=lua.globals().config
        assert "gyro_activation=custom\n" in current
        for i,k in enumerate(keys):
            assert k+"="+("on" if mask&(1<<i) else "off")+"\n" in current
        for foot,aim in [(True,True),(True,False),(False,True),(False,False)]:
            lua.globals().state.vehicle=0 if foot else (6 if aim else 1)
            lua.globals().state.mounted=not foot
            lua.globals().state.aim=6 if aim else 0
            tick((True,aim,foot))
        checks+=1
    cfg.activity=1
    lua.eval("events.onUpdate")(0.2)
    assert all(k+"=on\n" in lua.globals().config for k in keys)
    cfg.activity=4
    lua.eval("events.onUpdate")(0.2)
    assert all(k+"=on\n" in lua.globals().config for k in keys)
    cfg.sensitivityX=4.14;cfg.sensitivityY=1.76
    cfg.deadzone=0.75;cfg.tightening=1.25;cfg.touchPause=False
    lua.eval("events.onUpdate")(0.2)
    current=lua.globals().config
    assert "gyro_sensitivity_x=4.1" in current and "gyro_sensitivity_y=1.8" in current
    assert "gyro_deadzone=0.750" in current and "gyro_tightening=1.250" in current and "gyro_touch_pause=off" in current
    # No duplicate controls. Calibration flips in either direction, exactly once.
    lua.eval("events.onOverlayOpen")()
    lua.eval("events.onDraw")()
    lua.eval("events.onOverlayClose")()
    for i in range(2,4):
        cfg.calibration=not cfg.calibration
        lua.eval("events.onUpdate")(0.2)
        assert lua.globals().calibrations==i
        lua.eval("events.onUpdate")(0.5)
        assert lua.globals().calibrations==i
        checks+=1
    cfg.enabled=False
    cfg.calibration=not cfg.calibration
    lua.eval("events.onUpdate")(0.2)
    assert lua.globals().calibrations==3
    assert "gyro_activation=off" in lua.globals().config and not lua.globals().last[1]
    cfg.enabled=True
    lua.eval("events.onUpdate")(0.2)
    assert lua.globals().calibrations==3
    # Corrupted/unsupported state disables the core, not just the camera.
    cfg.activity=100
    lua.eval("events.onUpdate")(0.2)
    assert "gyro_activation=off" in lua.globals().config and not lua.globals().last[1]
    cfg.activity=1
    lua.eval("events.onUpdate")(0.2)
    assert "gyro_activation=always" in lua.globals().config
    assert lua.globals().calibrations==3
    lua.eval("events.onShutdown")()
    assert lua.globals().unbound>=2
    assert settings.read_bytes()==legacy
    os.chdir(cwd)
print(f"{checks} live mod entry-point gate assertions passed; config exactness, overlay editing, calibration invocation, and settings persistence verified.")
