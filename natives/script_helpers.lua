-- What BlurScriptHook adds for scripts and the console, with an example for each. This is the list "Script helpers" of
-- the reference: tools/make_page.py reads it, and the tests try every example.
--
-- --@ begins a group and --- an entry. What it does and its use follow as comments, then the example.

--@ Time

--- wait(milliseconds)
-- Lets the game go on and comes back after so many milliseconds. wait(0) is the next frame. It works in the script itself and in functions given to on_key(), command() and start(), but not in on_frame() and hook().
-- Use: Everything that takes time: countdowns, effects that end by themselves, waiting until a race has loaded.
on_key("F6", function()
    notify("Ready?", 1)
    wait(1000)
    notify("Go!")
end)

--- start(function, ...)
-- Runs a function beside the script, so that both go on. The function may use wait(). Everything after it is handed to the function.
-- Use: Two things at once, such as a clock that runs while the rest of the script goes on.
start(function(minutes)
    while true do
        wait(minutes * 60000)
        notify("Time for a break?")
    end
end, 30)

--- game_speed(factor) -> number
-- Sets how fast the game runs: 1 is normal, 0.3 is slow motion, 2 is twice as fast. It takes 0.05 to 4. Without a number it only tells how fast the game runs.
-- Use: Slow motion. In the console it is "speed 0.3".
game_speed(0.5)
wait(3000)
game_speed(1)

--- on_frame(function)
-- Runs a function for every picture the game shows. It gets the seconds since the last time. It must not use wait().
-- Use: Drawing on the screen, and watching for something that changes.
local seconds = 0
on_frame(function(passed)
    if in_race() then
        seconds = seconds + passed
        draw_text(0.02, 0.02, string.format("%.1f s", seconds))
    else
        seconds = 0
    end
end)

--@ Keys

--- on_key(key, function)
-- Runs a function whenever this key is pressed. Keys are called F1 to F24, A, 7, SPACE, ENTER, SHIFT, CTRL, LEFT, PAGEUP, HOME, NUMPAD5 and so on.
-- Use: Hotkeys. F7 opens the trainer and F8 the console, so take other ones.
on_key("F6", function()
    notify("You pressed F6")
end)

--- key_down(key) -> boolean
-- true while the key is held.
-- Use: Things that last as long as you hold a key.
on_frame(function()
    if key_down("TAB") then
        draw_text(0.5, 0.5, "You are holding Tab", { align = "centre" })
    end
end)

--- grab_keys(list)
-- The game no longer sees these keys, but on_key() and key_down() still do. grab_keys() without a list gives them back.
-- Use: Moving through a menu of your own with the arrow keys while the car or the game's menu stays as it is.
local open = false
on_key("F6", function()
    open = not open
    grab_keys(open and { "UP", "DOWN", "ENTER" } or nil)
end)

--@ On the screen

--- notify(text, seconds)
-- Shows a short message in the top left corner, for 4 seconds when you give no number.
-- Use: Telling the player that a hotkey worked.
notify("Endless power-ups are on", 3)

--- draw_text(x, y, text, options)
-- Writes on the screen for one frame, so call it in on_frame(). 0, 0 is the top left corner and 1, 1 the bottom right one. The options are size (1 is normal), colour ("FFCC00": red, green, blue), opacity (0 to 1) and align ("left", "centre", "right").
-- Use: A HUD of your own.
on_frame(function()
    draw_text(0.5, 0.05, "Hello", { size = 2, colour = "FFCC00", align = "centre" })
end)

--- draw_box(x, y, width, height, options)
-- Draws a filled box for one frame, from its top left corner. The options are colour and opacity. What is drawn later lies on top.
-- Use: Bars, and a dark background behind your texts.
on_frame(function()
    draw_box(0.40, 0.90, 0.20, 0.05, { colour = "000000", opacity = 0.6 })
    draw_text(0.5, 0.91, "On a dark background", { align = "centre" })
end)

--@ The game

--- in_race() -> boolean
-- true while a race is on the screen, also when it is paused.
-- Use: Most functions about cars only work in a race. Ask this first.
on_key("F6", function()
    if in_race() then
        notify("Cars in this race: " .. Amax.GetNumVehicles())
    else
        notify("This needs a race")
    end
end)

--- tune["Name"]
-- Reads a tuning variable, and tune["Name"] = value changes it. Numbers and true or false stand as they are, choices in quotes ("FlyCamera"). Colours and vectors are lists: { 1, 0, 0, 1 }.
-- Use: All of the list "Variables". In the console the words are get, set and find.
local normal = tune["Vehicle.Gravity"]
tune["Vehicle.Gravity"] = normal / 2
wait(5000)
tune["Vehicle.Gravity"] = normal

--- tune.run("Name")
-- Starts one of the commands the makers left in the game.
-- Use: All of the list "Commands". In the console the word is run.
on_key("F6", function()
    tune.run("Perks.Nitrous.Debug.SavePosition")
end)

--- tune.reset("Name") -> number
-- Gives a variable the game's own value again, or all of them when you give no name. Returns how many have changed.
-- Use: Cleaning up behind a script.
tune["Vehicle.Gravity"] = -2
wait(5000)
tune.reset("Vehicle.Gravity")

--- tune.find("words") -> table
-- Returns the names of all variables and commands that have these words in them.
-- Use: Looking around from a script. In the console it is "find gravity".
for _, name in ipairs(tune.find("gravity scale")) do
    print(name)
end

--- tune.save() -> number
-- Keeps all changed variables for the next start of the game, in the file tuning.ini beside your scripts. Returns how many.
-- Use: Settings you always want. In the console the word is save.
tune["Game.PreviouslyOnBlurEnabled"] = false
tune.save()

--- hook("Library.Name", function)
-- Runs your function whenever the game's own scripts call one of the game's functions. It gets the original function first, then what the game handed over, and its result goes back to the game.
-- Use: Finding out what a function is for, and changing what the game does.
hook("UIScreen.SetNextScreen", function(original, ...)
    print("The game opens", ...)
    return original(...)
end)

--- addon_cars() -> table
-- Returns the cars that the plugin BlurAddOns has brought into the game: id and pack (its name) of each. Without that plugin the list is empty.
-- Use: Offering new cars in a menu of your own.
for _, car in ipairs(addon_cars()) do
    print(car.id, car.pack)
end

--- game
-- Everything in the game's own Lua: its functions, screens and lists as the game sees them.
-- Use: Looking for things that are not in this reference, such as the functions of the game's screens.
for name, thing in pairs(game) do
    if type(thing) == "table" and tostring(name):sub(1, 2) == "UI" then
        print(name)
    end
end

--@ The console

--- print(...)
-- Writes to the console (F8) and into BlurScriptHook.log.
-- Use: Seeing what your script is doing.
print("Cars:", Amax.GetNumVehicles())

--- show(table, depth)
-- Writes a table with everything in it to the console, three levels deep when you give no number.
-- Use: Functions that return a table. In the console it happens by itself.
show(SinglePlayer.GameInfo())

--- command("word", function, help)
-- Adds a command of your own to the console. Your function gets the words that were typed behind it.
-- Use: Things that need a number or a name.
command("laps", function(words)
    tune["Cheats.NumEventLaps"] = tonumber(words[1]) or 0
    print("Laps in the next race:", tune["Cheats.NumEventLaps"])
end, "how many laps the next race has: laps 10")

--- script_name
-- The file name of the running script.
-- Use: Messages when you have several scripts.
print(script_name .. " is ready")
