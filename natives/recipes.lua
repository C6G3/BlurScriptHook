-- Ready-made pieces of scripts, for the start page of the reference: tools/make_page.py reads this file, and the tests try
-- every recipe.
--
-- --@ begins a group and --- a recipe. What it does follows as comments; "tried" means that the game did it when it was
-- tried in a race, and "console:" gives the same thing for the console.

--@ Driving

--- Slow motion while you hold a key
-- tried
-- The game is slow while you hold the B key.
-- console: speed 0.3
local slow = false

on_frame(function()
    local held = key_down("B")
    if held ~= slow then
        slow = held
        game_speed(slow and 0.3 or 1)
    end
end)

--- The gravity of the moon
-- tried
-- F6 changes the gravity for all cars. Press F6 again for the usual gravity.
-- console: set Vehicle.Gravity -1.6
on_key("F6", function()
    if tune["Vehicle.Gravity"] == -1.6 then
        tune.reset("Vehicle.Gravity")
        notify("Usual gravity")
    else
        tune["Vehicle.Gravity"] = -1.6
        notify("Gravity of the moon")
    end
end)

--- Keep a position and go back to it
-- tried
-- F5 keeps the position of your car. F6 puts the car back to this position. You can use this to practice a corner.
-- console: run Perks.Nitrous.Debug.SavePosition
on_key("F5", function()
    tune.run("Perks.Nitrous.Debug.SavePosition")
    notify("The position is kept")
end)

on_key("F6", function()
    tune.run("Perks.Nitrous.Debug.LoadPosition")
end)

--- A new start with your own countdown
-- F6 puts all cars back to the start, and holds them there for three seconds.
on_key("F6", function()
    if not in_race() then
        return
    end
    Amax.RestartCarsToStartPositions()
    Amax.DisableCarControls() -- nobody can drive
    for seconds = 3, 1, -1 do
        notify(seconds, 1)
        wait(1000)
    end
    tune["RLC.ZZTheBluePillZZ.EnableAllVehicles"] = true -- all can drive again
    notify("Go!")
end)

--- Ten laps instead of three
-- tried
-- Set this in the menu, before the race. It is for the next race. With 0, each race has its usual number of laps again.
-- console: set Cheats.NumEventLaps 10
tune["Cheats.NumEventLaps"] = 10

--- Roads of ice
-- All cars have less grip to the sides, and they slide through the corners. 1 is usual, and 0 is ice.
-- console: set Vehicle.TransverseGripScale 0.3
on_key("F6", function()
    if tune["Vehicle.TransverseGripScale"] < 0 then -- less than 0: the game uses its own value
        tune["Vehicle.TransverseGripScale"] = 0.3
        notify("The road is slippery")
    else
        tune.reset("Vehicle.TransverseGripScale")
        notify("The road is dry again")
    end
end)

--- Put the car back on the road
-- F6 puts your car back on the road. The game does the same when you drive off the track.
-- console: run Vehicle.Components.HandOfGod.TriggerHandOfGod
on_key("F6", function()
    if in_race() then
        tune.run("Vehicle.Components.HandOfGod.TriggerHandOfGod")
    end
end)

--- Turn your car over in the air
-- Your car jumps and turns over. For a higher jump, increase the second number of the variable Perks.FakePhysics.Flip.KickForce.
-- console: set Perks.FakePhysics.Flip.FlipForward true
on_key("F6", function()
    if in_race() then
        tune["Perks.FakePhysics.Flip.FlipForward"] = true
    end
end)

--@ Power-ups

--- A power-up on a key
-- tried
-- F6 gives you a Shunt. The names are Nitrous, Shunt, Bomb (the Mine), Shock, Blindfire (the Bolt), Barge, Repair and Shield.
-- console: set Perks.Gift.Any.Type Shunt
on_key("F6", function()
    if in_race() then
        tune["Perks.Gift.Any.VehicleIndex"] = Amax.GetPlayerVehicleIndex(0) -- who gets it: your car
        tune["Perks.Gift.Any.Type"] = "Shunt"                               -- what it is
        tune.run("Perks.Gift.Any.GrantPerk")                                -- gives it
    end
end)

--- Repair and nitro without pick-ups
-- tried
-- F5 repairs your car, and F6 gives it nitro. The command FirePerk gives you a power-up and uses it immediately.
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

--- Endless power-ups
-- tried
-- F6 sets this to on or off. While it is on, you keep each power-up after you use it.
-- console: set Perks.Gift.Any.Replenish true
on_key("F6", function()
    local on = not tune["Perks.Gift.Any.Replenish"]
    if on and in_race() then
        tune["Perks.Gift.Any.VehicleIndex"] = Amax.GetPlayerVehicleIndex(0)
    end
    tune["Perks.Gift.Any.Replenish"] = on
    notify(on and "Endless power-ups" or "Usual power-ups")
end)

--- Use power-ups without a pause
-- The game has a short pause between two power-ups. This removes the pause.
-- console: set Perks.DisableTime 0
tune["Perks.DisableTime"] = 0

--- Put all pick-ups back on the road
-- F6 puts each power-up back on the road, also those that a driver used.
-- console: set Perks.PickupActor.RespawnPickups true
on_key("F6", function()
    if in_race() then
        tune["Perks.PickupActor.RespawnPickups"] = true
        notify("All pick-ups are back")
    end
end)

--- Opponents without power-ups
-- The drivers of the computer do not use pick-ups.
-- console: set AmaxAI.DontUsePickups true
tune["AmaxAI.DontUsePickups"] = true

--- A Shunt for all cars
-- F6 gives the same power-up to each car in the race.
on_key("F6", function()
    if not in_race() then
        return
    end
    tune["Perks.Gift.Any.Type"] = "Shunt"
    for car = 0, Amax.GetNumVehicles() - 1 do -- the first car has the number 0
        tune["Perks.Gift.Any.VehicleIndex"] = car
        tune.run("Perks.Gift.Any.GrantPerk")
    end
    tune.reset("Perks.Gift.Any.VehicleIndex")
    notify("Each car has a Shunt")
end)

--@ Cameras and pictures

--- Watch the other cars
-- tried
-- Page Up and Page Down move the camera to a different car. Home moves it back to your car.
-- console: Amax.SpectateVehicle(3)
local watched = 0

local function watch(car)
    if in_race() then
        watched = car % Amax.GetNumVehicles() -- after the last car, the first car comes again
        Amax.SpectateVehicle(watched)
        notify("Car " .. watched, 1)
    end
end

on_key("PAGEUP", function() watch(watched + 1) end)
on_key("PAGEDOWN", function() watch(watched - 1) end)
on_key("HOME", function() watch(Amax.GetPlayerVehicleIndex(0)) end)

--- The photo camera during a race
-- tried
-- F6 starts the photo camera. Press F6 again to go back into the car.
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

--- A free camera for the gamepad
-- tried
-- F6 starts the free camera of the programmers. Press F6 again to stop it. You can also use "OrbitCamera", which turns around the car, and "TvCamera", which is at the side of the road.
-- console: set Camera2.CameraChoice FlyCamera
on_key("F6", function()
    local flying = tune["Camera2.CameraChoice"] == "FlyCamera"
    tune["Camera2.CameraChoice"] = flying and "GameFeed" or "FlyCamera"
end)

--- A screen without displays
-- F6 hides the displays and the menus of the game, and shows them again. You can use this for videos. The texts of the plugin stay on the screen.
-- console: set UI.Render false
on_key("F6", function()
    tune["UI.Render"] = not tune["UI.Render"]
end)

--- Fog on the track
-- F6 sets the fog to on or off. The usual value is 0.1, and a higher value makes more fog. The variable Render.Fog.Colour changes its color.
-- console: set Render.Fog.GlobalDensity 1
on_key("F6", function()
    if tune["Render.Fog.GlobalDensity"] < 1 then
        tune["Render.Fog.GlobalDensity"] = 1
    else
        tune.reset("Render.Fog.GlobalDensity")
    end
end)

--- Cars that lose their parts
-- Hits remove parts and wheels from the cars.
-- console: set Vehicle.Damage.Impact.DetachWheels true
tune["Vehicle.Damage.Parts.AllowDetaching"] = true
tune["Vehicle.Damage.Impact.DetachParts"] = true
tune["Vehicle.Damage.Impact.DetachWheels"] = true

--- Cars without damage
-- The cars stay without dents and scratches. You can use this for pictures and videos.
-- console: set Game.DisableVehicleVisualDamage true
tune["Game.DisableVehicleVisualDamage"] = true

--@ On the screen

--- Your position in the race
-- tried
-- Shows your position at the top of the screen in a race for one player.
on_frame(function()
    if in_race() and not Amax.IsGamePaused() and Amax.SP_IsStreetRace() then
        local _, place = Amax.SP_StreetRaceState() -- the second value is your position
        if place then
            local text = place .. " / " .. Amax.GetNumVehicles()
            draw_text(0.5, 0.03, text, { size = 2.2, align = "centre" })
        end
    end
end)

--- A bar for the engine speed
-- tried
-- Shows a bar at the bottom of the screen. The bar becomes red when it is time for the next gear.
on_frame(function()
    local revs = in_race() and Amax.GetRevs01(1) -- 0 to 1
    if revs then
        local colour = revs > 0.9 and "FF4020" or "FFA030"
        draw_box(0.40, 0.95, 0.20, 0.014, { colour = "000000", opacity = 0.5 })
        draw_box(0.40, 0.95, 0.20 * revs, 0.014, { colour = colour })
    end
end)

--- Do something at the start of a race
-- tried
-- Use this for all that must occur one time in each race.
start(function()
    while true do
        while not in_race() do -- waits for the start of a race
            wait(500)
        end
        notify("Good luck!")
        while in_race() do -- waits for its end
            wait(500)
        end
        notify("The race is over")
    end
end)

--@ Menus and sounds

--- Your own menu
-- F6 opens the menu. The arrow keys select a line, and Enter runs it. The script test_dear_imgui_menu.lua of the plugin is a larger example.
local menu = {
    { "Gravity off", function() tune["Vehicle.Gravity"] = 0 end },
    { "Slow motion", function() game_speed(0.3) end },
    { "Set all back", function() game_speed(1); tune.reset() end },
}
local open, line = false, 1

on_key("F6", function()
    open = not open
    grab_keys(open and { "UP", "DOWN", "ENTER" } or nil) -- the game does not see these keys while the menu is open
end)
on_key("UP", function() line = math.max(1, line - 1) end)
on_key("DOWN", function() line = math.min(#menu, line + 1) end)
on_key("ENTER", function()
    if open then
        menu[line][2]() -- the function of this line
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

--- No "Previously on Blur"
-- The game does not show the summary when you continue the career. To keep this for the next start of the game, type save in the console.
-- console: set Game.PreviouslyOnBlurEnabled false
tune["Game.PreviouslyOnBlurEnabled"] = false

--@ Find data

--- All data of the race
-- tried
-- F6 writes the city, the track, the laps and all cars into the console.
-- console: Amax.GetLevelData()
on_key("F6", function()
    show(Amax.GetLevelData())
end)

--- Which screen is open?
-- tried
-- Writes the script file of each screen into the console when the screen opens. Use these names for UIScreen.SetNextScreen.
-- console: UIScreen.GetCurrentScreen()
local last

on_frame(function()
    local screen = UIScreen.GetCurrentScreen()
    if screen ~= last then
        last = screen
        print("screen:", screen)
    end
end)

--- Which functions does the game call?
-- The console shows each call of UISystem.PlaySound with its values. You can use the name of each other function from the list "Natives".
hook("UISystem.PlaySound", function(original, ...)
    print("UISystem.PlaySound", ...)
    return original(...)
end)

--- All variables with a word in their name
-- Type values fog in the console. You can use all other words also.
command("values", function(words)
    for _, name in ipairs(tune.find(table.concat(words, " "))) do
        local ok, value = pcall(function() return tune[name] end) -- pcall: an error does not stop the script
        if ok then
            show({ [name] = value })
        end
    end
end, "shows variables with their values: values fog")
