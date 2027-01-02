-- test_dear_imgui_menu: a test, and a small menu that changes the game. The plugin shows it with Dear ImGui (draw_box, draw_text).
--
--   F7                   opens and closes the menu
--   arrow up, down       selects a line               (or 8 and 2 on the number pad)
--   arrow left, right    changes the value            (or 4 and 6)
--   Enter                does it, or the next value   (or 5)
--
-- While the menu is open, the game does not get the arrow keys and Enter.
-- The menu does not keep the values. When you start the game again, all values are as usual.
-- To add a line, copy a line in the list  menu  below. In the console, "find <word>" shows
-- more variables, and "natives <word>" shows more functions.

local OPEN_KEY = "F7"


-- Types of lines -----------------------------------------------------------------------------
-- Each line has a label. It can also have these functions: value() gives the text on the right, change(-1 or 1)
-- is for the arrows left and right, and enter() is for the Enter key.

local function action(label, fn)
    return { label = label, enter = fn }
end

local function switch(label, read, write)
    return {
        label = label,
        value = function() return read() and "on" or "off" end,
        change = function(direction) write(direction > 0) end,
        enter = function() write(not read()) end,
    }
end

-- A list of { value, name }. read() gives the value at this moment, and write(value) changes it.
local function choice(label, values, read, write)
    local function place()
        local current = read()
        for i, entry in ipairs(values) do
            if entry[1] == current or (type(entry[1]) == "number" and math.abs(entry[1] - current) < 0.001) then
                return i
            end
        end
    end
    return {
        label = label,
        value = function()
            local i = place()
            return i and (values[i][2] or tostring(values[i][1])) or tostring(read())
        end,
        change = function(direction)
            local entry = values[(place() or 1) + direction]
            if entry then
                write(entry[1])
            end
        end,
        enter = function() write(values[(place() or 0) % #values + 1][1]) end,
    }
end

-- The same for a variable of the game.
local function setting(label, variable, values)
    return choice(label, values, function() return tune[variable] end, function(value) tune[variable] = value end)
end


-- The functions of the lines -----------------------------------------------------------------

-- The number of your car, or nil if there is no race. The first car has the number 0.
local function my_car()
    if in_race() then
        return Amax.GetPlayerVehicleIndex(0)
    end
    notify("This needs a running race")
end

local powerup = "Nitrous"
local powerups = {
    { "Nitrous" }, { "Shunt" }, { "Bomb", "Mine" }, { "Shock" }, { "Blindfire", "Bolt" }, { "Barge" }, { "Repair" }, { "Shield" },
}

local function gift(command, kind)
    local car = my_car()
    if car then
        tune["Perks.Gift.Any.VehicleIndex"] = car
        tune["Perks.Gift.Any.Type"] = kind or powerup
        tune.run(command)
    end
end

-- The game can do this only for car 0. This is your car, except in split screen.
local function place(command, message)
    local car = my_car()
    if car == 0 then
        tune.run(command)
        notify(message)
    elseif car then
        notify("This only works for car 0, and you are car " .. car)
    end
end

local watched -- the car that the camera follows, if it is not yours
local function watch(car)
    local mine = my_car()
    if mine then
        car = (car or mine) % Amax.GetNumVehicles()
        Amax.SpectateVehicle(car)
        watched = car ~= mine and car or nil
    end
end

local photo = false
local function photo_camera(on)
    if on ~= photo and my_car() then
        photo = on
        if on then
            Amax.StartPhotoCam()
        else
            Amax.EndPhotoCam()
        end
    end
end

-- For events in which the game selects the car: an add-on car of the plugin BlurAddOns replaces it at the start of the race.
-- After the race, you have your car again.
local addon_car = false
local addon_choices = { { false, "none" } }
local races = 0

local function find_addon_cars()
    for i, car in ipairs(addon_cars()) do
        addon_choices[i + 1] = { car.id, car.pack }
    end
end

hook("Amax.SetCurrentCar", function(original, number, ...)
    if not addon_car then
        return original(number, ...)
    end
    races = races + 1
    local this_race = races
    start(function()
        for _ = 1, 90 do -- waits for the loading screen, 90 seconds at most
            wait(1000)
            if in_race() then
                break
            end
        end
        while in_race() do
            wait(1000)
        end
        if this_race == races then
            original(number)
        end
    end)
    return original(addon_car, ...)
end)


-- The menu -----------------------------------------------------------------------------------

local give = choice("Give me a power-up", powerups, function() return powerup end, function(kind) powerup = kind end)
give.enter = function() gift("Perks.Gift.Any.GrantPerk") end

local menu = {
    give,
    action("    and fire it right away", function() gift("Perks.Gift.Any.FirePerk") end),
    switch("Endless power-ups", function() return tune["Perks.Gift.Any.Replenish"] end, function(on)
        local car = on and my_car()
        if car then
            tune["Perks.Gift.Any.VehicleIndex"] = car
        end
        tune["Perks.Gift.Any.Replenish"] = car and true or false
    end),
    action("Repair my car", function() gift("Perks.Gift.Any.FirePerk", "Repair") end),
    action("Remember this place", function() place("Perks.Nitrous.Debug.SavePosition", "Remembered") end),
    action("Go back there", function() place("Perks.Nitrous.Debug.LoadPosition", "Back again") end),
    choice("Game speed", {
        { 0.1 }, { 0.25 }, { 0.5 }, { 0.75 }, { 1, "normal" }, { 1.25 }, { 1.5 }, { 2 },
    }, game_speed, game_speed),
    setting("Gravity", "Vehicle.Gravity", {
        { -20, "heavy" }, { -9.8, "normal" }, { -5, "light" }, { -1.6, "moon" }, { 0, "none" }, { 2, "upwards" },
    }),
    {
        label = "Watch car",
        value = function() return watched and tostring(watched) or "mine" end,
        change = function(direction) watch((watched or 0) + direction) end,
        enter = function() watch() end,
    },
    switch("Photo camera", function() return photo end, photo_camera),
    setting("Camera", "Camera2.CameraChoice", {
        { "GameFeed", "normal" }, { "FlyCamera", "flying (gamepad)" }, { "OrbitCamera", "around the car" }, { "TvCamera", "TV" },
    }),
    setting("Rivals and power-ups", "AmaxAI.DontUsePickups", { { false, "use them" }, { true, "leave them" } }),
    choice("Race in an add-on car", addon_choices, function() return addon_car end, function(car) addon_car = car end),
    setting("Laps, next race", "Cheats.NumEventLaps", { { 0, "as usual" }, { 1 }, { 2 }, { 3 }, { 5 }, { 10 } }),
    action("Everything back to normal", function()
        game_speed(1)
        tune.reset()
        notify("Everything is back to normal")
    end),
}


-- The keys and the screen --------------------------------------------------------------------

local open = false
local selected = 1

on_key(OPEN_KEY, function()
    open = not open
    find_addon_cars()
    grab_keys(open and { "UP", "DOWN", "LEFT", "RIGHT", "ENTER" } or nil)
end)

local function menu_key(key, other_key, fn)
    local function pressed()
        if open then
            fn(menu[selected])
        end
    end
    on_key(key, pressed)
    on_key(other_key, pressed)
end
menu_key("UP", "NUMPAD8", function() selected = (selected - 2) % #menu + 1 end)
menu_key("DOWN", "NUMPAD2", function() selected = selected % #menu + 1 end)
menu_key("LEFT", "NUMPAD4", function(line) if line.change then line.change(-1) end end)
menu_key("RIGHT", "NUMPAD6", function(line) if line.change then line.change(1) end end)
menu_key("ENTER", "NUMPAD5", function(line) line.enter() end)

local LEFT, TOP, WIDTH, LINE = 0.03, 0.22, 0.32, 0.036

on_frame(function()
    if not open then
        return
    end
    draw_box(LEFT, TOP, WIDTH, LINE * (#menu + 2.2), { colour = "0B0E14", opacity = 0.80 })
    draw_box(LEFT, TOP, WIDTH, 0.004, { colour = "FF7319" })
    draw_text(LEFT + 0.010, TOP + 0.012, "test_dear_imgui_menu", { colour = "FF7319" })
    draw_text(LEFT + WIDTH - 0.010, TOP + 0.015, "a rough test", { size = 0.85, colour = "9AA3B0", align = "right" })
    for i, line in ipairs(menu) do
        local y = TOP + LINE * (i + 0.2)
        if i == selected then
            draw_box(LEFT, y, WIDTH, LINE, { colour = "FF7319", opacity = 0.35 })
        end
        draw_text(LEFT + 0.010, y + 0.006, line.label)
        if line.value then
            draw_text(LEFT + WIDTH - 0.010, y + 0.006, "< " .. line.value() .. " >", { colour = "9FD8FF", align = "right" })
        end
    end
    draw_text(LEFT + 0.010, TOP + LINE * (#menu + 1.4), "Arrows  move, change     Enter  select     " .. OPEN_KEY .. "  close",
        { size = 0.85, colour = "9AA3B0" })
end)
