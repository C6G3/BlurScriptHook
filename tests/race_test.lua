-- A test for the running game, with you at the wheel. It shows what it does on the screen and asks
-- what you see: F9 is yes, F11 is no. The answers go into scripts\BlurScriptHook.log.
--
--   .\tools\blur.ps1 -File tests\race_test.lua
--
-- Send it at any time; it waits for a race. In the end all values are back to normal.

local panel, answer

on_frame(function()
    if panel then
        draw_box(0.22, 0.10, 0.56, 0.115, { colour = "0B0E14", opacity = 0.82 })
        draw_box(0.22, 0.10, 0.56, 0.004, { colour = "FF7319" })
        draw_text(0.5, 0.118, panel[1], { size = 1.25, align = "centre" })
        draw_text(0.5, 0.170, panel[2], { size = 1.1, align = "centre", colour = "9FD8FF" })
    end
end)
on_key("F9", function() answer = "yes" end)
on_key("F11", function() answer = "no" end)

local function log(...)
    print("TEST", ...)
end

local function tell(text, seconds, below)
    panel = { text, below or "" }
    wait(seconds * 1000)
end

local function ask(name, question, seconds)
    answer = nil
    local left = seconds or 45
    while not answer and left > 0 do
        panel = { question, "F9 = yes        F11 = no" }
        wait(100)
        left = left - 0.1
    end
    log("answer", name, answer or "none")
    return answer
end

-- Runs something that may fail. It must not wait().
local function try(name, fn)
    local ok, message = pcall(fn)
    log(ok and "done" or "FAILED", name, ok and "" or message)
    return ok
end

local function value(name, fn)
    local results = { pcall(fn) }
    local parts = {}
    for i = 2, table.maxn(results) do
        parts[#parts + 1] = tostring(results[i])
    end
    log(results[1] and "value" or "FAILED", name, table.concat(parts, "  "))
    if results[1] and type(results[2]) == "table" then
        show(results[2], 2)
    end
    return results[2]
end

log("waiting for a race")
while not in_race() do
    wait(500)
end
answer = nil
while not answer do
    panel = { "BlurScriptHook test: press F9 when you are driving", "Your answers during the test: F9 = yes, F11 = no" }
    wait(100)
end

-- What the natives say ----------------------------------------------------------------------

local car = value("Amax.GetPlayerVehicleIndex(0)", function() return Amax.GetPlayerVehicleIndex(0) end)
value("Amax.GetNumVehicles()", function() return Amax.GetNumVehicles() end)
value("Amax.GetGameMode()", function() return Amax.GetGameMode() end)
value("Amax.IsGamePaused()", function() return Amax.IsGamePaused() end)
value("Amax.SP_IsStreetRace()", function() return Amax.SP_IsStreetRace() end)
value("Amax.SP_StreetRaceState()", function() return Amax.SP_StreetRaceState() end)
value("Amax.GetRevs01(1)", function() return Amax.GetRevs01(1) end)
value("Amax.GetSpectateVehicleData(car)", function() return Amax.GetSpectateVehicleData(car) end)
value("Amax.GetLevelData()", function() return Amax.GetLevelData() end)
value("UIScreen.GetCurrentScreen()", function() return UIScreen.GetCurrentScreen() end)

-- Power-ups ---------------------------------------------------------------------------------

local function gift(kind, command)
    return try(command .. " " .. kind, function()
        tune["Perks.Gift.Any.VehicleIndex"] = car
        tune["Perks.Gift.Any.Type"] = kind
        tune.run("Perks.Gift.Any." .. command)
    end)
end

if gift("Shunt", "GrantPerk") then
    ask("grant", "Did you just get a Shunt, the red one?")
end

try("endless on", function() tune["Perks.Gift.Any.Replenish"] = true end)
ask("endless", "Fire a power-up more than once. Do you still have it?")
try("endless off", function() tune["Perks.Gift.Any.Replenish"] = false end)

tell("A nitro boost comes now. Drive straight ahead", 3)
if gift("Nitrous", "FirePerk") then
    ask("fire", "Did your car just use nitro by itself?")
end

ask("crashed", "Crash into things until you have lost health, then press F9", 90)
if gift("Repair", "FirePerk") then
    wait(2500)
    ask("repair", "Did your health just come back?")
end

-- Places, time and gravity ------------------------------------------------------------------

if car == 0 then
    try("remember place", function() tune.run("Perks.Nitrous.Debug.SavePosition") end)
    tell("I remember this place. Drive on", 6, "In a few seconds you go back there")
    if try("back to place", function() tune.run("Perks.Nitrous.Debug.LoadPosition") end) then
        ask("place", "Did you jump back?")
    end
end

try("slow motion", function() game_speed(0.3) end)
wait(1500)
ask("slow motion", "Is everything in slow motion now?")
try("normal speed", function() game_speed(1) end)

try("gravity", function() tune["Vehicle.Gravity"] = -2.5 end)
ask("gravity", "Drive over a bump. Is the car lighter now?")
try("normal gravity", function() tune.reset("Vehicle.Gravity") end)

-- Cameras ------------------------------------------------------------------------------------

if try("spectate", function() Amax.SpectateVehicle((car + 1) % Amax.GetNumVehicles()) end) then
    ask("spectate", "Do you see another car now?", 20)
    try("spectate back", function() Amax.SpectateVehicle(car) end)
end
if try("photo camera", function() Amax.StartPhotoCam() end) then
    ask("photo", "Did the camera leave the car? Try the mouse", 20)
    try("photo camera off", function() Amax.EndPhotoCam() end)
end
for _, camera in ipairs({ "OrbitCamera", "TvCamera", "FlyCamera" }) do
    if try(camera, function() tune["Camera2.CameraChoice"] = camera end) then
        wait(1500)
        ask(camera, "Do you see the race from another camera now?", 20)
        try("camera back", function() tune["Camera2.CameraChoice"] = "GameFeed" end)
        wait(1000)
    end
end
ask("camera back", "Is the camera behind your car again?", 20)

log("reset", tune.reset())
tell("That was all. Thank you!", 4)
panel = nil
log("finished")
