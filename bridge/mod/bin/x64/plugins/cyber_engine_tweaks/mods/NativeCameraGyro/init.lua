-- SPDX-License-Identifier: GPL-3.0-only
local GameUI = require("GameUI")
local file = "settings.ini"
local modes = {"off", "always", "aiming", "on_foot", "custom"}
local modeNames = {"Off", "Always", "Only while aiming", "Only while on foot", "Custom"}
local spaces = {"player","world","local_yaw","local_roll","local_yaw_roll","laser_pointer"}
local spaceNames = {"Player","World","Local yaw","Local roll","Local yaw + roll","Laser pointer"}
local cfg = {mode=4, space=1, sx=2.0, sy=2.0, deadzone=0.0, tighten=1.5, touch=true, footAim=true, footFree=true, vehicleAim=false, vehicleFree=false}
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
    return string.format("[controller]\ngyro_activation=%s\ngyro_space=%s\ngyro_sensitivity_x=%.1f\ngyro_sensitivity_y=%.1f\ngyro_deadzone=%.3f\ngyro_tightening=%.3f\ngyro_touch_pause=%s\ngyro_custom_on_foot_aiming=%s\ngyro_custom_on_foot_not_aiming=%s\ngyro_custom_vehicle_aiming=%s\ngyro_custom_vehicle_not_aiming=%s\n",
        modes[cfg.mode], spaces[cfg.space], cfg.sx, cfg.sy, cfg.deadzone, cfg.tighten, boolText(cfg.touch),
        boolText(cfg.footAim), boolText(cfg.footFree), boolText(cfg.vehicleAim), boolText(cfg.vehicleFree))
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
    cfg.space=enumIndex(spaces,parsed.gyro_space=="laser" and "laser_pointer" or parsed.gyro_space,cfg.space)
    cfg.sx=number(parsed.gyro_sensitivity_x,cfg.sx,true)
    cfg.sy=number(parsed.gyro_sensitivity_y,cfg.sy,true)
    cfg.deadzone=number(parsed.gyro_deadzone,cfg.deadzone)
    cfg.tighten=number(parsed.gyro_tightening,cfg.tighten)
    if parsed.gyro_touch_pause then cfg.touch=not (parsed.gyro_touch_pause=="off" or parsed.gyro_touch_pause=="false" or parsed.gyro_touch_pause=="0") end
    cfg.footAim=readBool(parsed.gyro_custom_on_foot_aiming,cfg.footAim)
    cfg.footFree=readBool(parsed.gyro_custom_on_foot_not_aiming,cfg.footFree)
    cfg.vehicleAim=readBool(parsed.gyro_custom_vehicle_aiming,cfg.vehicleAim)
    cfg.vehicleFree=readBool(parsed.gyro_custom_vehicle_not_aiming,cfg.vehicleFree)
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
    cfg.sx=number(listener.sensitivityX,2.0,true)
    cfg.sy=number(listener.sensitivityY,2.0,true)
    cfg.deadzone=number(listener.deadzone,0.0)
    cfg.tighten=number(listener.tightening,1.5)
    cfg.touch=listener.touchPause
    local flags={listener.customFootAim,listener.customFootFree,listener.customVehicleAim,listener.customVehicleFree}
    for i=1,4 do
        if type(flags[i])~="boolean" then error("Invalid custom activation settings") end
    end
    cfg.footAim,cfg.footFree,cfg.vehicleAim,cfg.vehicleFree=flags[1],flags[2],flags[3],flags[4]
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
            cfg.space=combo("Motion space",cfg.space,spaceNames)
            cfg.sx=changedFloat("Horizontal sensitivity",cfg.sx,true)
            cfg.sy=changedFloat("Vertical sensitivity",cfg.sy,true)
            cfg.deadzone=changedFloat("Deadzone",cfg.deadzone,false)
            cfg.tighten=changedFloat("Tightening",cfg.tighten,false)
            local value,changed=ImGui.Checkbox("Pause on touchpad contact",cfg.touch)
            if changed then dirty=true; cfg.touch=value end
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
