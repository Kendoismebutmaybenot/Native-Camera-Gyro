-- SPDX-License-Identifier: GPL-3.0-only
local GameUI = require("GameUI")
local file = "settings.ini"
local modes = {"off", "always", "aiming", "on_foot", "custom"}
local modeNames = {"Off", "Always", "Only while aiming", "Only while on foot", "Custom"}
local spaces = {"player","world","local_yaw","local_roll","local_yaw_roll","laser_pointer"}
local spaceNames = {"Player","World","Local yaw","Local roll","Local yaw + roll","Laser pointer"}
local recenterButtons={"unbound","l3","r3","touchpad","dpad_up","dpad_right","dpad_down","dpad_left","touchpad_double_tap"}
local recenterNames={"Unbound","L3","R3","Touchpad click","D-pad Up","D-pad Right","D-pad Down","D-pad Left","Touchpad double-tap (no click)"}
local backends={"auto","direct_hid","sdl3"}
local backendNames={"Automatic","Direct DualSense HID","SDL3"}
local sdlSlotNames={"Automatic","1","2","3","4","5","6","7","8"}
local cfg = {mode=4,backend=1,sdlSlot=1,steamDeckHid=false, space=1, sx=2.5, sy=2.5, ads=1.0, deadzone=0.0, tighten=1.5, touch=true, footAim=true, footFree=true, vehicleAim=false, vehicleFree=false, flick=false, flickThreshold=0.90, flickDuration=0.10,recenter=9}
local ready, overlay, dirty, error_logged = false, false, false, false
local status, message = 0, ""
local nativeMenu, listener, calibrationBaseline, lastNativeConfig = false, nil, nil, nil
local pollRemaining = 0
local lastGateReason, pendingGateReason, gateReasonAge = nil, nil, 0

local function traceGate(reason, delta)
    if reason ~= pendingGateReason then
        pendingGateReason=reason
        gateReasonAge=0
    end
    gateReasonAge=gateReasonAge+math.max(0,tonumber(delta) or 0.016)
    if reason~=lastGateReason and (lastGateReason==nil or gateReasonAge>=0.5) then
        print("Native Camera Gyro: gameplay "..reason)
        lastGateReason=reason
    end
end
local function releaseListener()
    if listener then
        pcall(function() listener:Unbind() end)
        listener=nil
    end
    calibrationBaseline,lastNativeConfig=nil,nil
end
local function boolText(value) return value and "on" or "off" end
local function serialize()
    return string.format("[controller]\ngyro_activation=%s\ngyro_backend=%s\ngyro_sdl_slot=%d\ngyro_steam_deck_hid=%s\ngyro_space=%s\ngyro_sensitivity_x=%.1f\ngyro_sensitivity_y=%.1f\ngyro_ads_multiplier=%.1f\ngyro_deadzone=%.3f\ngyro_tightening=%.3f\ngyro_touch_pause=%s\ngyro_custom_on_foot_aiming=%s\ngyro_custom_on_foot_not_aiming=%s\ngyro_custom_vehicle_aiming=%s\ngyro_custom_vehicle_not_aiming=%s\nflick_stick=%s\nflick_outer_threshold=%.2f\nflick_duration=%.2f\nrecenter_button=%s\n",
        modes[cfg.mode], backends[cfg.backend], cfg.sdlSlot-1, boolText(cfg.steamDeckHid), spaces[cfg.space], cfg.sx, cfg.sy, cfg.ads, cfg.deadzone, cfg.tighten, boolText(cfg.touch),
        boolText(cfg.footAim), boolText(cfg.footFree), boolText(cfg.vehicleAim), boolText(cfg.vehicleFree), boolText(cfg.flick), cfg.flickThreshold, cfg.flickDuration, recenterButtons[cfg.recenter])
end
local function readBool(value, fallback)
    if value=="on" or value=="true" or value=="1" then return true end
    if value=="off" or value=="false" or value=="0" then return false end
    return fallback
end
local function enumIndex(list, value, fallback)
    for i,v in ipairs(list) do if v == value then return i end end
    return fallback
end
local function number(value, fallback, tenth)
    local n=tonumber(value)
    if not n or n ~= n or n == math.huge or n == -math.huge then return fallback end
    n=math.max(0,math.min(10,n))
    return tenth and math.floor(n*10+0.5)/10 or n
end
local function adsGain(v)
    return math.max(0.1, math.min(3.0, number(v,1.0,true)))
end
local function flickNumber(value, fallback, min, max)
    local n=tonumber(value)
    if not n or n ~= n or n == math.huge or n == -math.huge then return fallback end
    return math.floor(math.max(min,math.min(max,n))*100+0.5)/100
end
local function load()
    local f=io.open(file,"r")
    if not f then return end
    local parsed={}
    for line in f:lines() do
        local key,value=line:match("^%s*([a-z_]+)%s*=%s*([^;#]+)")
        if key and value then parsed[key]=value:match("^%s*(.-)%s*$"):lower() end
    end
    f:close()
    cfg.mode=enumIndex(modes,parsed.gyro_activation,cfg.mode)
    cfg.backend=enumIndex(backends,parsed.gyro_backend,1)
    cfg.steamDeckHid=readBool(parsed.gyro_steam_deck_hid,false)
    local slot=tonumber(parsed.gyro_sdl_slot)
    cfg.sdlSlot=slot and slot>=0 and slot<=8 and slot%1==0 and slot+1 or 1
    cfg.space=enumIndex(spaces,parsed.gyro_space=="laser" and "laser_pointer" or parsed.gyro_space,cfg.space)
    cfg.sx=number(parsed.gyro_sensitivity_x,cfg.sx,true)
    cfg.sy=number(parsed.gyro_sensitivity_y,cfg.sy,true)
    cfg.ads=adsGain(parsed.gyro_ads_multiplier)
    cfg.deadzone=number(parsed.gyro_deadzone,cfg.deadzone)
    cfg.tighten=number(parsed.gyro_tightening,cfg.tighten)
    if parsed.gyro_touch_pause then cfg.touch=not (parsed.gyro_touch_pause=="off" or parsed.gyro_touch_pause=="false" or parsed.gyro_touch_pause=="0") end
    cfg.footAim=readBool(parsed.gyro_custom_on_foot_aiming,cfg.footAim)
    cfg.footFree=readBool(parsed.gyro_custom_on_foot_not_aiming,cfg.footFree)
    cfg.vehicleAim=readBool(parsed.gyro_custom_vehicle_aiming,cfg.vehicleAim)
    cfg.vehicleFree=readBool(parsed.gyro_custom_vehicle_not_aiming,cfg.vehicleFree)
    cfg.flick=readBool(parsed.flick_stick,false)
    cfg.flickThreshold=flickNumber(parsed.flick_outer_threshold,0.90,0.50,0.95)
    cfg.flickDuration=flickNumber(parsed.flick_duration,0.10,0.05,0.25)
    cfg.recenter=enumIndex(recenterButtons,parsed.recenter_button,parsed.recenter_button and 1 or 9)
end
local function apply(save)
    local data=serialize()
    if save then
        local f,err=io.open(file,"w")
        if not f then message="Cannot save settings: "..tostring(err); return false end
        local wrote=f:write(data)
        local closed=f:close()
        if not wrote or not closed then message="Could not save settings."; return false end
    end
    NCG_Config(data)
    dirty=false
    if save then message="Settings saved." end
    return true
end
local function invalidate()
    if ready then NCG_SetState(false,false,false) end
end
-- The framework owns persistence; do not read or write the legacy INI while
-- its listener is active. A missing class with Mod Settings loaded fails closed.
local function refreshNative()
    if not listener then
        local object=NewObject("NativeCameraGyroMenuSettings")
        if not object or not object:Bind() then return false end
        listener=object
    end
    local m,sp=listener:ReadActivation(),listener:ReadSpace()
    if type(m)~="number" or not modes[m+1] or type(sp)~="number" or not spaces[sp+1] then error("Invalid native menu state") end
    if type(listener.touchPause)~="boolean" or type(listener.calibration)~="boolean" then error("Invalid native menu toggle") end
    cfg.mode,cfg.space=m+1,sp+1
    local backend=listener:ReadBackend()
    cfg.backend=type(backend)=="number" and backends[backend+1] and backend+1 or 1
    cfg.steamDeckHid=listener.steamDeckHid==true
    local slot=tonumber(listener.sdlSlot)
    cfg.sdlSlot=slot and slot>=0 and slot<=8 and slot%1==0 and slot+1 or 1
    cfg.sx=number(listener.sensitivityX,2.5,true)
    cfg.sy=number(listener.sensitivityY,2.5,true)
    cfg.ads=adsGain(listener.adsMultiplier)
    cfg.deadzone=number(listener.deadzone,0.0)
    cfg.tighten=number(listener.tightening,1.5)
    cfg.touch=listener.touchPause
    local flags={listener.customFootAim,listener.customFootFree,listener.customVehicleAim,listener.customVehicleFree}
    for i=1,4 do
        if type(flags[i])~="boolean" then error("Invalid custom activation settings") end
    end
    cfg.footAim,cfg.footFree,cfg.vehicleAim,cfg.vehicleFree=flags[1],flags[2],flags[3],flags[4]
    if type(listener.flickStick)~="boolean" then error("Invalid Flick Stick setting") end
    cfg.flick=listener.flickStick
    cfg.flickThreshold=flickNumber(listener.flickThreshold,0.90,0.50,0.95)
    cfg.flickDuration=flickNumber(listener.flickDuration,0.10,0.05,0.25)
    local recenter=listener:ReadRecenter()
    cfg.recenter=type(recenter)=="number" and recenterButtons[recenter+1] and recenter+1 or 1
    local data=serialize()
    if data~=lastNativeConfig then
        invalidate()
        NCG_Config(data)
        print("Native Camera Gyro: settings applied ("..modeNames[cfg.mode]..", "..spaceNames[cfg.space]..")")
        lastNativeConfig=data
    end
    local requested=listener.calibration
    if calibrationBaseline~=nil and requested~=calibrationBaseline and cfg.mode~=1 then
        invalidate()
        NCG_Calibrate()
    end
    calibrationBaseline=requested
    return true
end
local function checkGame()
    if overlay then return false,false,false,"blocked: CET overlay" end
    if dirty then return false,false,false,"blocked: pending fallback settings" end
    if cfg.mode==1 then return false,false,false,"blocked: Off" end
    if GameUI.IsTutorial() then return false,false,false,"blocked: tutorial" end
    if GameUI.IsShard() then return false,false,false,"blocked: shard" end
    -- GameUI.IsDefault deliberately excludes VehicleMounted and VehicleRace,
    -- even when these are ordinary free-look gameplay. Admit only those two
    -- mounted contexts as well; GetState.isDefault excludes non-gameplay UI.
    if not GameUI.IsDefault() then
        local state=GameUI.GetState()
        local context=state.context and state.context.value
        if not (state.isDefault and state.isVehicle and (context==6 or context==9)) then
            local reason="blocked: GameUI"
            for _, key in ipairs({"isDetached","isLoading","isMenu","isScene","isScanner","isQuickHack","isPopup","isWheel","isDevice","isFastTravel","isBraindance","isCyberspace","isPhoto","isEditor"}) do
                if state[key] then reason=reason.." "..key end
            end
            return false,false,false,reason.." context="..tostring(context)
        end
    end
    local player=Game.GetPlayer()
    if not player then return false,false,false,"blocked: no player" end
    if not player:IsAttached() then return false,false,false,"blocked: player detached" end
    if player:IsDead() then return false,false,false,"blocked: dead" end
    -- blackboardDefs is not a CET global. The actual game exports the
    -- AllBlackboardDefinitions instance through this RTTI function.
    local blackboardDefs=Game.GetAllBlackboardDefs()
    local system=Game.GetBlackboardSystem()
    if not blackboardDefs or not system then return false,false,false,"blocked: blackboard definitions or system unavailable" end
    local ui=system:Get(blackboardDefs.UI_System)
    local psm=system:GetLocalInstanced(player:GetEntityID(), blackboardDefs.PlayerStateMachine)
    local vh=system:Get(blackboardDefs.UI_ActiveVehicleData)
    local photo=system:Get(blackboardDefs.PhotoMode)
    local bd=system:Get(blackboardDefs.Braindance)
    if not ui or not psm or not vh or not photo or not bd then
        return false,false,false,"blocked: missing board"..(not ui and " UI" or "")..(not psm and " PSM" or "")..(not vh and " Vehicle" or "")..(not photo and " Photo" or "")..(not bd and " Braindance" or "")
    end
    if ui:GetBool(blackboardDefs.UI_System.IsInMenu) then return false,false,false,"blocked: UI menu" end
    if photo:GetBool(blackboardDefs.PhotoMode.IsActive) then return false,false,false,"blocked: photo mode" end
    if bd:GetBool(blackboardDefs.Braindance.IsActive) then return false,false,false,"blocked: braindance" end
    local scene=psm:GetInt(blackboardDefs.PlayerStateMachine.SceneTier)
    if scene < 1 or scene >= 3 then return false,false,false,"blocked: scene tier "..tostring(scene) end
    local vehicle=psm:GetInt(blackboardDefs.PlayerStateMachine.Vehicle)
    if vehicle < 0 or vehicle > 7 or vehicle==4 or vehicle==7 then return false,false,false,"blocked: vehicle transition "..tostring(vehicle) end
    local mounted=vh:GetBool(blackboardDefs.UI_ActiveVehicleData.IsPlayerMounted)
    -- Checking both local state and vehicle mount makes driver and passenger exclude the on-foot mode.
    local onFoot=not mounted and vehicle==0 and not Game.GetMountedVehicle(player)
    local aiming=psm:GetInt(blackboardDefs.PlayerStateMachine.UpperBody)==6
    -- gamePSMUpperBodyStates.Aim == 6. Verified against the actual game's
    -- driver-combat AND autodrive-combat aim context decisions (same value).
    -- Do not treat the brake, a trigger press or simply a drawn weapon as aim.
    return true, aiming, onFoot, "open: "..(onFoot and "on foot" or "mounted")..(aiming and ", aiming" or "")
end
registerForEvent("onInit",function()
    local ok,err=pcall(function()
        if NCG_Mode()==-1 then error("Native bridge unavailable") end
        ready=true
        invalidate()
        releaseListener()
        nativeMenu=NCG_HasModSettings()
        pollRemaining=0
        if not nativeMenu then
            load()
            apply(false)
        else
            -- Nothing moves until the real configuration class has bound.
            cfg.mode=1
            NCG_Config(serialize())
        end
        GameUI.Observe()
    end)
    if not ok then
        if ready then pcall(invalidate) end
        ready=false
        message="Native Camera Gyro failed to initialize: "..tostring(err)
        print(message)
    end
end)
registerForEvent("onUpdate",function(delta)
    if not ready then return end
    if nativeMenu then
        pollRemaining=pollRemaining-math.max(0,tonumber(delta) or 0.016)
        if pollRemaining<=0 then
            pollRemaining=0.1
            local ok,bound=pcall(refreshNative)
            if not ok or not bound then
                invalidate()
                releaseListener()
                cfg.mode=1
                NCG_Config(serialize())
                if not error_logged then
                    print("Native Camera Gyro waiting for its Mod Settings page: "..(ok and "not registered yet" or tostring(bound)))
                    error_logged=true
                end
                return
            end
        end
        if not listener then invalidate(); return end
    end
    local ok,allowed,aiming,onFoot,reason=pcall(checkGame)
    if not ok then
        if not error_logged then print("Native Camera Gyro stopped on unrecognized game state: "..tostring(allowed)); error_logged=true end
        invalidate()
        return
    end
    error_logged=false
    traceGate(reason,delta)
    NCG_SetState(allowed,aiming,onFoot)
    status=NCG_Status()
end)
registerForEvent("onOverlayOpen",function() overlay=true; invalidate() end)
registerForEvent("onOverlayClose",function() overlay=false; invalidate() end)
registerForEvent("onShutdown",function() pcall(invalidate); releaseListener(); ready=false end)
local function combo(label,index,items)
    if ImGui.BeginCombo(label,items[index]) then
        for i,name in ipairs(items) do
            if ImGui.Selectable(name,i==index) and i~=index then index=i; dirty=true end
        end
        ImGui.EndCombo()
    end
    return index
end
-- Capabilities describe the currently selected, fresh controller only.
-- Zero is deliberately treated as unknown: do not erase a saved preference
-- merely because there is no controller, a backend change is pending, or a
-- connected controller does not expose a particular physical control.
local function currentCapabilities()
    local ok, mask=pcall(NCG_InputCapabilities)
    if not ok or type(mask)~="number" or mask<0 or mask>511 or mask%1~=0 then return 0 end
    return mask
end
local function hasCapability(mask,bit)
    return math.floor(mask / 2^bit) % 2 == 1
end
local function recenterLabels(mask)
    local names={}
    for i,name in ipairs(recenterNames) do
        -- enum index 2..8 -> mask bits 0..6; index 9 -> physical contact bit 7.
        names[i]=i>1 and mask~=0 and not hasCapability(mask,i-2)
            and (name.." (not on current controller)") or name
    end
    return names
end
local function changedFloat(label,value,tenth)
    local new,changed=ImGui.InputFloat(label,value,tenth and 0.1 or 0.25,1, tenth and "%.1f" or "%.2f")
    if changed then dirty=true; return number(new,value,tenth) end
    return value
end
registerForEvent("onDraw",function()
    if not overlay or nativeMenu then return end
    if ImGui.Begin("Native Camera Gyro") then
        if not ready then ImGui.TextWrapped(message ~= "" and message or "Native bridge unavailable. Check required versions."); ImGui.End(); return end
        cfg.mode=combo("Gyro activation",cfg.mode,modeNames)
        if cfg.mode==5 then
            -- The four choices remain saved when switching presets.
            for _,entry in ipairs({
                {"On foot: aiming","footAim"},
                {"On foot: not aiming","footFree"},
                {"In vehicle: aiming","vehicleAim"},
                {"In vehicle: not aiming","vehicleFree"}
            }) do
                local value,changed=ImGui.Checkbox(entry[1],cfg[entry[2]])
                if changed then dirty=true; cfg[entry[2]]=value end
            end
        end
        if cfg.mode~=1 then
            cfg.backend=combo("Gyro backend",cfg.backend,backendNames)
            ImGui.TextWrapped("Automatic prefers direct DualSense/Edge HID, then the first eligible physical SDL3 controller. Choose SDL3 explicitly to select a numbered slot.")
            if cfg.backend==3 then
                cfg.sdlSlot=combo("SDL3 controller slot",cfg.sdlSlot,sdlSlotNames)
                local deck,deckChanged=ImGui.Checkbox("Experimental Steam Deck native HID",cfg.steamDeckHid)
                if deckChanged then cfg.steamDeckHid=deck;dirty=true end
                if cfg.steamDeckHid then ImGui.TextWrapped("SDL may temporarily alter Steam Deck trackpad/lizard-mode behaviour. Disable or restart if controls conflict.") end
                ImGui.TextWrapped("SDL3 requires physical gyro and accelerometer access. Slot Automatic selects the first eligible gamepad; see the mod log for the numbered slots. Virtual controllers may hide motion sensors.")
            end
            cfg.space=combo("Motion space",cfg.space,spaceNames)
            cfg.sx=changedFloat("Horizontal sensitivity",cfg.sx,true)
            cfg.sy=changedFloat("Vertical sensitivity",cfg.sy,true)
            cfg.ads=adsGain(changedFloat("ADS sensitivity multiplier",cfg.ads,true))
            cfg.deadzone=changedFloat("Deadzone",cfg.deadzone,false)
            cfg.tighten=changedFloat("Tightening",cfg.tighten,false)
            local capabilities=currentCapabilities()
            if capabilities==0 then
                ImGui.TextWrapped("Waiting for fresh controller capabilities. Options stay saved even when a controller is unavailable.")
            end
            local value,changed=ImGui.Checkbox("Pause on touchpad contact",cfg.touch)
            if changed then dirty=true; cfg.touch=value end
            if cfg.touch and capabilities~=0 and not hasCapability(capabilities,7) then
                ImGui.TextWrapped("Touch pause is inactive: the current controller does not report physical touch contacts.")
            end
            local flick,changedFlick=ImGui.Checkbox("Flick Stick",cfg.flick)
            if changedFlick then cfg.flick=flick; dirty=true end
            if cfg.flick then
                if capabilities~=0 and not hasCapability(capabilities,8) then
                    ImGui.TextWrapped("Flick Stick is inactive: the current controller does not expose both right-stick axes.")
                end
                local threshold,changedThreshold=ImGui.InputFloat("Flick outer threshold",cfg.flickThreshold,0.05,0.1,"%.2f")
                if changedThreshold then cfg.flickThreshold=flickNumber(threshold,cfg.flickThreshold,0.50,0.95); dirty=true end
                local duration,changedDuration=ImGui.InputFloat("Flick duration (seconds)",cfg.flickDuration,0.01,0.05,"%.2f")
                if changedDuration then cfg.flickDuration=flickNumber(duration,cfg.flickDuration,0.05,0.25); dirty=true end
            end
            cfg.recenter=combo("Recenter camera button",cfg.recenter,recenterLabels(capabilities))
            if cfg.recenter>1 and capabilities~=0 and not hasCapability(capabilities,cfg.recenter-2) then
                ImGui.TextWrapped("Recenter binding is inactive on the current controller; your choice is retained for another controller.")
            end
            ImGui.TextWrapped("Hold your controller still for calibration.")
            if ImGui.Button("Recalibrate gyro") then if not dirty then NCG_Calibrate() else message="Apply settings before calibration." end end
            local statuses={"", "Calibrating (keep controller still)", "Calibrated", "No controller", "Calibration unavailable", "Movement detected: retry while still"}
            ImGui.TextWrapped(statuses[status+1] or "")
        end
        if ImGui.Button("Apply and save") then apply(true) end
        ImGui.TextWrapped(dirty and "Unsaved settings. Gyro paused until applied." or message)
    end
    ImGui.End()
end)
