-- Ready-made pieces of scripts, for the start page of the reference: tools/make_page.py reads this file, and the tests try
-- every recipe.
--
-- --@ begins a group and --- a recipe. What it does follows as comments; "tried" means that the game did it when it was
-- tried in a race, and "console:" gives the same thing for the console.

--@ Driving

--- Slow motion while you hold a key
-- tried
-- Everything slows down as long as you hold B.
-- console: speed 0.3
local slow = false

on_frame(function()
    local held = key_down("B")
    if held ~= slow then
        slow = held
        game_speed(slow and 0.3 or 1)
    end
end)

--- Gravity like on the moon
-- tried
-- F6 makes all cars light, and heavy again.
-- console: set Vehicle.Gravity -1.6
on_key("F6", function()
    if tune["Vehicle.Gravity"] == -1.6 then
        tune.reset("Vehicle.Gravity")
        notify("Back on earth")
    else
        tune["Vehicle.Gravity"] = -1.6
        notify("Welcome to the moon")
    end
end)

--- Remember a place and jump back to it
-- tried
-- F5 remembers where you are, F6 puts you back there. Good for practising a corner.
-- console: run Perks.Nitrous.Debug.SavePosition
on_key("F5", function()
    tune.run("Perks.Nitrous.Debug.SavePosition")
    notify("Remembered")
end)

on_key("F6", function()
    tune.run("Perks.Nitrous.Debug.LoadPosition")
end)

--- A new start with a countdown of your own
-- F6 puts all cars back on the grid, holds them there, and lets them go after three seconds.
on_key("F6", function()
    if not in_race() then
        return
    end
    Amax.RestartCarsToStartPositions()
    Amax.DisableCarControls()
    for seconds = 3, 1, -1 do
        notify(seconds, 1)
        wait(1000)
    end
    tune["RLC.ZZTheBluePillZZ.EnableAllVehicles"] = true
    notify("Go!")
end)

--- Ten laps instead of three
-- tried
-- Set it in the menu; it counts for the next race. 0 gives every race its own number again.
-- console: set Cheats.NumEventLaps 10
tune["Cheats.NumEventLaps"] = 10

--- Roads of ice
-- All cars get less sideways grip and drift around the corners. 1 is normal, 0 is ice.
-- console: set Vehicle.TransverseGripScale 0.3
on_key("F6", function()
    if tune["Vehicle.TransverseGripScale"] < 0 then
        tune["Vehicle.TransverseGripScale"] = 0.3
        notify("Careful, slippery!")
    else
        tune.reset("Vehicle.TransverseGripScale")
        notify("The road is dry again")
    end
end)

--- Put me back on the road
-- What the game does when you drive off the track, whenever you like.
-- console: run Vehicle.Components.HandOfGod.TriggerHandOfGod
on_key("F6", function()
    if in_race() then
        tune.run("Vehicle.Components.HandOfGod.TriggerHandOfGod")
    end
end)

--- Flip your car
-- Your car makes a somersault. A higher second number of KickForce throws it higher.
-- console: set Perks.FakePhysics.Flip.FlipForward true
on_key("F6", function()
    if in_race() then
        tune["Perks.FakePhysics.Flip.FlipForward"] = true
    end
end)

--@ Power-ups

--- A power-up on a key
-- tried
-- F6 gives you a Shunt. The kinds are called Nitrous, Shunt, Bomb (the Mine), Shock, Blindfire (the Bolt), Barge, Repair and Shield.
-- console: set Perks.Gift.Any.Type Shunt
on_key("F6", function()
    if in_race() then
        tune["Perks.Gift.Any.VehicleIndex"] = Amax.GetPlayerVehicleIndex(0)
        tune["Perks.Gift.Any.Type"] = "Shunt"
        tune.run("Perks.Gift.Any.GrantPerk")
    end
end)

--- Repair and nitro without pick-ups
-- tried
-- FirePerk gives you a power-up and uses it at once.
-- console: run Perks.Gift.Any.FirePerk
local function use(kind)
    if in_race() then
        tune["Perks.Gift.Any.VehicleIndex"] = Amax.GetPlayerVehicleIndex(0)
        tune["Perks.Gift.Any.Type"] = kind
        tune.run("Perks.Gift.Any.FirePerk")
    end
end

on_key("F5", function() use("Repair") end)
on_key("F6", function() use("Nitrous") end)

--- Never run out of power-ups
-- tried
-- You keep a power-up when you fire it.
-- console: set Perks.Gift.Any.Replenish true
on_key("F6", function()
    local on = not tune["Perks.Gift.Any.Replenish"]
    if on and in_race() then
        tune["Perks.Gift.Any.VehicleIndex"] = Amax.GetPlayerVehicleIndex(0)
    end
    tune["Perks.Gift.Any.Replenish"] = on
    notify(on and "Endless power-ups" or "Power-ups run out again")
end)

--- Fire as fast as you can press
-- The game makes you wait for a moment between two power-ups. This takes the pause away.
-- console: set Perks.DisableTime 0
tune["Perks.DisableTime"] = 0

--- Bring all pick-ups back
-- F6 puts every power-up on the road again, also those that somebody has just taken.
-- console: set Perks.PickupActor.RespawnPickups true
on_key("F6", function()
    if in_race() then
        tune["Perks.PickupActor.RespawnPickups"] = true
        notify("The road is full again")
    end
end)

--- Opponents without power-ups
-- The computer drivers leave the pick-ups alone, so it is all about driving.
-- console: set AmaxAI.DontUsePickups true
tune["AmaxAI.DontUsePickups"] = true

--- Everybody gets a Shunt
-- F6 hands the same power-up to every car in the race.
on_key("F6", function()
    if not in_race() then
        return
    end
    tune["Perks.Gift.Any.Type"] = "Shunt"
    for car = 0, Amax.GetNumVehicles() - 1 do
        tune["Perks.Gift.Any.VehicleIndex"] = car
        tune.run("Perks.Gift.Any.GrantPerk")
    end
    tune.reset("Perks.Gift.Any.VehicleIndex")
    notify("Good luck, everybody")
end)

--@ Cameras and pictures

--- Watch the other cars
-- tried
-- Page Up and Page Down go from car to car, Home brings the camera back to you.
-- console: Amax.SpectateVehicle(3)
local watched = 0

local function watch(car)
    if in_race() then
        watched = car % Amax.GetNumVehicles()
        Amax.SpectateVehicle(watched)
        notify("Car " .. watched, 1)
    end
end

on_key("PAGEUP", function() watch(watched + 1) end)
on_key("PAGEDOWN", function() watch(watched - 1) end)
on_key("HOME", function() watch(Amax.GetPlayerVehicleIndex(0)) end)

--- The photo camera in the middle of a race
-- tried
-- F6 lets the camera go, F6 again takes you back into the car.
-- console: Amax.StartPhotoCam()
local photo = false

on_key("F6", function()
    if not in_race() then
        return
    end
    photo = not photo
    if photo then
        Amax.StartPhotoCam()
    else
        Amax.EndPhotoCam()
    end
end)

--- Fly around with the gamepad
-- tried
-- The makers' own free camera. "OrbitCamera" turns around the car and "TvCamera" films from the side of the road.
-- console: set Camera2.CameraChoice FlyCamera
on_key("F6", function()
    local flying = tune["Camera2.CameraChoice"] == "FlyCamera"
    tune["Camera2.CameraChoice"] = flying and "GameFeed" or "FlyCamera"
end)

--- A clean picture for videos
-- F6 hides the HUD and all menus, and brings them back. What the plugin draws stays.
-- console: set UI.Render false
on_key("F6", function()
    tune["UI.Render"] = not tune["UI.Render"]
end)

--- Fog on the track
-- 0.1 is what the game starts with. Try a higher number, and another colour with Render.Fog.Colour.
-- console: set Render.Fog.GlobalDensity 1
on_key("F6", function()
    if tune["Render.Fog.GlobalDensity"] < 1 then
        tune["Render.Fog.GlobalDensity"] = 1
    else
        tune.reset("Render.Fog.GlobalDensity")
    end
end)

--- Cars that fall apart
-- Hits tear off parts and wheels.
-- console: set Vehicle.Damage.Impact.DetachWheels true
tune["Vehicle.Damage.Parts.AllowDetaching"] = true
tune["Vehicle.Damage.Impact.DetachParts"] = true
tune["Vehicle.Damage.Impact.DetachWheels"] = true

--- Cars without dents and scratches
-- For pictures and videos.
-- console: set Game.DisableVehicleVisualDamage true
tune["Game.DisableVehicleVisualDamage"] = true

--@ On the screen

--- Your place in the race
-- tried
-- Large numbers at the top of the screen, in a single-player race.
on_frame(function()
    if in_race() and not Amax.IsGamePaused() and Amax.SP_IsStreetRace() then
        local _, place = Amax.SP_StreetRaceState()
        if place then
            local text = place .. " / " .. Amax.GetNumVehicles()
            draw_text(0.5, 0.03, text, { size = 2.2, align = "centre" })
        end
    end
end)

--- A rev counter
-- tried
-- A bar at the bottom of the screen that turns red when it is time to change gear.
on_frame(function()
    local revs = in_race() and Amax.GetRevs01(1)
    if revs then
        local colour = revs > 0.9 and "FF4020" or "FFA030"
        draw_box(0.40, 0.95, 0.20, 0.014, { colour = "000000", opacity = 0.5 })
        draw_box(0.40, 0.95, 0.20 * revs, 0.014, { colour = colour })
    end
end)

--- Do something when a race begins
-- tried
-- The same frame works for everything that should happen once per race.
start(function()
    while true do
        while not in_race() do
            wait(500)
        end
        notify("Good luck!")
        while in_race() do
            wait(500)
        end
        notify("That was it")
    end
end)

--@ Menus and sounds

--- A menu of your own
-- F6 opens it, the arrow keys choose a line and Enter does it. The script test_dear_imgui_menu.lua that comes with the plugin is a larger example.
local menu = {
    { "Gravity off", function() tune["Vehicle.Gravity"] = 0 end },
    { "Slow motion", function() game_speed(0.3) end },
    { "Everything back to normal", function() game_speed(1); tune.reset() end },
}
local open, line = false, 1

on_key("F6", function()
    open = not open
    grab_keys(open and { "UP", "DOWN", "ENTER" } or nil)
end)
on_key("UP", function() line = math.max(1, line - 1) end)
on_key("DOWN", function() line = math.min(#menu, line + 1) end)
on_key("ENTER", function()
    if open then
        menu[line][2]()
    end
end)

on_frame(function()
    if not open then
        return
    end
    draw_box(0.03, 0.30, 0.30, 0.04 * #menu + 0.02, { opacity = 0.8 })
    for i, entry in ipairs(menu) do
        local colour = i == line and "FF7319" or "FFFFFF"
        draw_text(0.04, 0.27 + 0.04 * i, entry[1], { colour = colour })
    end
end)

--- A sound from the menus
-- The other sounds are in the list "Enums", under SoundEffect.
-- console: UISystem.PlaySound(UIEnums.SoundEffect.RankUp)
on_key("F6", function()
    UISystem.PlaySound(UIEnums.SoundEffect.RankUp)
end)

--- Skip "Previously on Blur"
-- No more recap when you go on with the career. Type save in the console to keep it that way.
-- console: set Game.PreviouslyOnBlurEnabled false
tune["Game.PreviouslyOnBlurEnabled"] = false

--@ Finding things out

--- Everything about the running race
-- tried
-- F6 writes the city, the track, the laps and all cars to the console.
-- console: Amax.GetLevelData()
on_key("F6", function()
    show(Amax.GetLevelData())
end)

--- Which screen is open?
-- tried
-- Writes the script file of every screen to the console as it opens. These names are what UIScreen.SetNextScreen wants.
-- console: UIScreen.GetCurrentScreen()
local last

on_frame(function()
    local screen = UIScreen.GetCurrentScreen()
    if screen ~= last then
        last = screen
        print("screen:", screen)
    end
end)

--- What does the game call, and with what?
-- Put any function of the list "Natives" in place of UISystem.PlaySound and play: the console shows every call.
hook("UISystem.PlaySound", function(original, ...)
    print("UISystem.PlaySound", ...)
    return original(...)
end)

--- All variables about something
-- Type "values fog" into the console, or any other word instead of fog.
command("values", function(words)
    for _, name in ipairs(tune.find(table.concat(words, " "))) do
        local ok, value = pcall(function() return tune[name] end)
        if ok then
            show({ [name] = value })
        end
    end
end, "variables with their values: values fog")
