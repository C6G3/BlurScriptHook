-- What BlurScriptHook adds for scripts and the console, with an example for each. This is the list "Script helpers" of
-- the reference: tools/make_page.py reads it, and the tests try every example.
--
-- --@ begins a group and --- an entry. What it does and its use follow as comments, then the example.

--@ Time

--- wait(milliseconds)
-- Waits for this time while the game continues. wait(0) waits for the next frame. You can use it in the script itself, and in the functions for on_key(), command() and start(). You cannot use it in the functions for on_frame() and hook().
-- Use: Countdowns, effects that stop after some time, and scripts that must wait for a race.
on_key("F6", function()
    notify("Ready?", 1) -- the message shows for one second
    wait(1000)          -- 1000 milliseconds are one second
    notify("Go!")
end)

--- start(function, ...)
-- Runs a function at the same time as the script. The function can use wait(). All values that you write after the function go to the function.
-- Use: Two tasks at the same time, for example a clock that continues while the script does other work.
start(function(minutes)
    while true do
        wait(minutes * 60000)
        notify("Time for a break?")
    end
end, 30) -- 30 is the value of minutes

--- game_speed(factor) -> number
-- Sets the speed of the game: 1 is usual, 0.3 is slow motion, and 2 is two times as fast. The limits are 0.05 and 4. Without a number, the function only gives you the speed.
-- Use: Slow motion. In the console, type speed 0.3.
game_speed(0.5) -- half of the usual speed
wait(3000)
game_speed(1)   -- the usual speed again

--- on_frame(function)
-- Runs a function for each frame of the game. The function gets the number of seconds since the last frame. It cannot use wait().
-- Use: Text and boxes on the screen, and a check for something that changes.
local seconds = 0
on_frame(function(passed)
    if in_race() then
        seconds = seconds + passed
        draw_text(0.02, 0.02, string.format("%.1f s", seconds)) -- "%.1f": one decimal digit
    else
        seconds = 0
    end
end)

--@ Keys

--- on_key(key, function)
-- Runs a function each time the player presses this key. The names of the keys are F1 to F24, A, 7, SPACE, ENTER, SHIFT, CTRL, LEFT, PAGEUP, HOME, NUMPAD5 and so on.
-- Use: Your own hotkeys. Do not use F7 and F8: F7 opens the menu of test_dear_imgui_menu.lua, and F8 opens the console.
on_key("F6", function()
    notify("You pressed F6")
end)

--- key_down(key) -> boolean
-- true while the player holds the key.
-- Use: Functions that continue only while the player holds a key.
on_frame(function()
    if key_down("TAB") then
        draw_text(0.5, 0.5, "You hold the Tab key", { align = "centre" })
    end
end)

--- grab_keys(list)
-- Hides these keys from the game. on_key() and key_down() continue to see them. grab_keys() without a list gives all keys back to the game.
-- Use: A menu of your own that uses the arrow keys, while the car and the menus of the game do not move.
local open = false
on_key("F6", function()
    open = not open
    grab_keys(open and { "UP", "DOWN", "ENTER" } or nil) -- the list while the menu is open, and no list when it is closed
end)

--@ On the screen

--- notify(text, seconds)
-- Shows a short message in the top left corner. Without a number of seconds, the message stays for 4 seconds.
-- Use: Tell the player that a hotkey worked.
notify("Endless power-ups are on", 3)

--- draw_text(x, y, text, options)
-- Writes a text on the screen for one frame, thus use it in on_frame(). 0, 0 is the top left corner of the screen, and 1, 1 is the bottom right corner. The options are size (1 is usual), colour ("FFCC00": red, green and blue, as on web pages), opacity (0 to 1) and align ("left", "centre" or "right").
-- Use: A display of your own.
on_frame(function()
    draw_text(0.5, 0.05, "Hello", { size = 2, colour = "FFCC00", align = "centre" })
end)

--- draw_box(x, y, width, height, options)
-- Makes a filled box for one frame. x and y are its top left corner. The options are colour and opacity. Each new item is on top of the items before it.
-- Use: Bars, and a dark area behind your texts.
on_frame(function()
    draw_box(0.40, 0.90, 0.20, 0.05, { colour = "000000", opacity = 0.6 })
    draw_text(0.5, 0.91, "On a dark background", { align = "centre" })
end)

--@ The game

--- in_race() -> boolean
-- true while a race is on the screen. It is also true during a pause.
-- Use: Most functions for cars work only in a race. Do this check first.
on_key("F6", function()
    if in_race() then
        notify("Cars in this race: " .. Amax.GetNumVehicles())
    else
        notify("Start a race first")
    end
end)

--- tune["Name"]
-- Reads a variable of the game. tune["Name"] = value changes it. Write numbers, true and false as they are. Write a word between quotation marks ("FlyCamera"). Colors and vectors are lists: { 1, 0, 0, 1 }.
-- Use: All items of the list "Variables". In the console, the commands are get, set and find.
local normal = tune["Vehicle.Gravity"]  -- keep the usual value
tune["Vehicle.Gravity"] = normal / 2
wait(5000)
tune["Vehicle.Gravity"] = normal

--- tune.run("Name")
-- Runs one of the commands that the programmers left in the game.
-- Use: All items of the list "Commands". In the console, the command is run.
on_key("F6", function()
    tune.run("Perks.Nitrous.Debug.SavePosition")
end)

--- tune.reset("Name") -> number
-- Gives a variable the value of the game again. Without a name, it does this for all variables. It gives you the number of variables that changed.
-- Use: Remove the changes of a script when it ends.
tune["Vehicle.Gravity"] = -2
wait(5000)
tune.reset("Vehicle.Gravity")

--- tune.find("words") -> table
-- Gives you the names of all variables and commands that contain these words.
-- Use: Find names from a script. In the console, type find gravity.
for _, name in ipairs(tune.find("gravity scale")) do -- each name that contains the two words
    print(name)
end

--- tune.save() -> number
-- Keeps all changed variables for the next start of the game. They go into the file tuning.json, in the folder of your scripts. It gives you the number of variables in this file.
-- Use: Settings that you always want. In the console, the command is save.
tune["Game.PreviouslyOnBlurEnabled"] = false
tune.save()

--- hook("Library.Name", function)
-- Runs your function each time the scripts of the game call one of the functions of the game. Your function gets the original function first, and then all values of the call. The result of your function goes back to the game.
-- Use: Find out how the game uses a function, or change what the game does.
hook("UIScreen.SetNextScreen", function(original, ...) -- ... are all values of the call
    print("The game opens", ...)
    return original(...) -- without this line, the game does not open the screen
end)

--- addon_cars() -> table
-- Gives you the cars that the plugin BlurAddOns added to the game. Each car has an id (its number) and a pack (its name). Without this plugin, the list is empty.
-- Use: Show new cars in a menu of your own.
for _, car in ipairs(addon_cars()) do
    print(car.id, car.pack)
end

--- game
-- Contains all that the scripts of the game have: functions, screens and lists.
-- Use: Find items that are not in this reference, for example the functions of the screens.
for name, thing in pairs(game) do
    if type(thing) == "table" and tostring(name):sub(1, 2) == "UI" then -- only the lists whose names start with "UI"
        print(name)
    end
end

--@ Your car

--- car.open(part, degrees, seconds, sound) -> boolean
-- Opens a door, a lid or a window of your car. The plugin BlurTriggers is necessary. The names of the parts are the same as in BlurTriggers.json: "Door Left", "Bonnet", "Boot", "Window Right", "Mirror Left" and so on. If you do not write a value, the plugin uses the usual value for this part. An empty text ("") as the sound gives no sound. You get false if your car does not have the part, or if there is no car.
-- Use: Your own key for a door.
on_key("F6", function()
    car.open("Door Left", 65, 0.8, "door open.wav") -- 65 degrees, in 0.8 seconds
end)

--- car.close(part, seconds, sound) -> boolean
-- Closes a part that is open. It also attaches a part that is loose after car.loosen() or after a crash.
-- Use: Close all parts before you drive.
for _, part in ipairs({ "Door Left", "Door Right", "Bonnet", "Boot" }) do
    car.close(part)
end

--- car.toggle(part, degrees, seconds) -> boolean
-- Opens the part if it is closed, and closes it if it is open. You get true when the part opens.
-- Use: A function for a trigger of BlurTriggers. In the trigger, write "script" (the name of your file) and "function": "door". Then each click runs the function in this example. It gets the part, the event ("left", "right", "middle", "wheel" or "key"), the steps of the mouse wheel, and the name of the trigger.
function door(part, event, amount, trigger)
    if car.toggle(part) then
        notify(trigger .. " opens")
    end
end

--- car.usual(part, event, amount) -> boolean
-- Does the same as a trigger with "function": "open". A click opens the part or closes it. The mouse wheel moves the part step by step.
-- Use: In a function for a trigger, when you want the usual movement and something more.
function door(part, event, amount)
    car.usual(part, event, amount)
    if event == "left" then
        notify("Careful with your fingers", 2)
    end
end

--- car.slide(part, right, up, forward, seconds, sound) -> boolean
-- Moves a part in a straight line. The distances are in meters. The sound continues while the part moves.
-- Use: A rear wing that goes up, or a cover that moves to the side. For a window, use car.open: it also turns the glass, thus the glass stays in the door.
car.slide("Wing BackLeft", 0, 0.1, 0, 1) -- 0.1 meters up, in one second

--- car.loosen(part, degrees, sound) -> boolean
-- Makes a part loose. The physics of the game then move the part while you drive, up to this number of degrees. car.close() attaches the part again.
-- Use: Drive with a door that is not fully closed.
car.loosen("Door Right", 40)

--- car.position(part) -> number
-- Tells you how far a part is open at this moment, from 0 to 1. You get nil if your car does not have the part. car.is_open(part) gives you true if the part is open, and also while it opens.
-- Use: Wait until a part is open.
car.open("Bonnet")
while (car.position("Bonnet") or 1) < 1 do -- "or 1": does not wait if there is no car
    wait(0)
end
notify("The bonnet is open")

--- car.animate(clip, to, seconds, sound) -> number
-- Plays a clip. A clip is an animation of the parts of your car, for example a roof that folds. It is a .cycle file, as the game has for its trucks and diggers. The value to is 1 for the end of the clip, 0 for its start, or a number between them. Without this value, the clip goes to its end, and the next time back to its start. The sound continues while the parts move. You get the position that the clip goes to, or false if there is no such clip.
-- "roof.cycle" is the clip in the folder of your script. If there is none, it is the clip in the folder animations of the car, and then the clip in the folder scripts\BlurTriggers. "roadster/roof.cycle" is the clip of the add-on roadster. It moves the parts of your car that have the same names. BlurTriggers 0.6 and BlurAddOns 0.17 are necessary.
-- Use: A roof that a click opens and closes, and that the mouse wheel moves step by step.
function roof(part, event, amount)
    if event == "wheel" then
        car.animate("roof.cycle", car.animation("roof.cycle") + amount / 8) -- eight steps are the full movement
    else
        car.animate("roof.cycle", nil, 2.5, "roof motor.wav") -- nil: to the other end, in 2.5 seconds
    end
end

--- car.animation(clip) -> number
-- Tells you the position of a clip at this moment, from 0 (its start) to 1 (its end). You get nil if your car does not have the clip.
-- Use: Tell the player that the roof is open.
if (car.animation("roof.cycle") or 0) > 0 then
    notify("Your roof is open")
end

--- car.now() -> table
-- Gives you the values of your car at this moment. You get nil if you do not sit in a car. speed is in meters each second, and kmh is in kilometers each hour. revs is the engine speed, and rev_limit is its maximum. gear is -1 for reverse. throttle and brake are 0 to 1, and steering is -1 (left) to 1 (right). hands is the angle of the steering wheel, in degrees to the right. g is a list with the forces on the car: right, up, forward. seconds is the time of the game, which is slower in slow motion. engine, lights, high_beam, handbrake and on_ground are true or false.
-- Use: All that must follow the car: a needle, a display of your own, or a message at 300 km/h.
on_frame(function()
    local now = car.now()
    if now and now.kmh > 300 then
        draw_text(0.45, 0.8, string.format("%.0f km/h", now.kmh)) -- "%.0f": no decimal digits
    end
end)

--- car.turn(part, degrees, point, direction) -> boolean
-- Turns a part of your car from its usual position, and holds it there. The part turns around a line. point is a position on this line, in meters from the center of the car: right, up, forward. direction is the direction of the line. If you look at the end of the line, more degrees turn the part clockwise. Without a line, the function uses the last line that you wrote for this part, or the hinge of the part. You get false if your car does not have the part. An add-on car can have parts with other names, for example "Needle Speed".
-- Use: The needle of a speedometer, a fan, or a wing that tilts. Use it in on_frame() for a part that moves all the time.
on_frame(function()
    local now = car.now()
    if now then
        car.turn("Wing BackLeft", now.brake * 25, { 0, 0.75, -2.1 }, { 1, 0, 0 }) -- the full brake turns the wing by 25 degrees
    end
end)

--- car.shift(part, right, up, forward) -> boolean
-- Moves a part of your car from its usual position, and holds it there. The distances are in meters. You can use it together with car.turn. You get false if your car does not have the part.
-- Use: An engine that vibrates, or a wing that goes up. The script scripts\BlurScriptHook\living_cars.lua shows this.
on_frame(function()
    local now = car.now()
    if now then
        car.shift("Engine Block", 0, 0.001 * math.sin(now.seconds * 60), 0) -- up and down by 1 millimeter
    end
end)

--- car.label(trigger, text, text2, ...) -> boolean
-- Changes the text near the pointer for a trigger. Write one text for each event of the trigger. trigger is its name in BlurTriggers.json. Without a text, the text from BlurTriggers.json shows again. You get false if there is no such trigger.
-- Use: A knob that shows its value.
local temperature = 21
function knob(part, event, amount, trigger)
    temperature = temperature + (amount > 0 and 0.5 or -0.5) -- each step of the mouse wheel is half a degree
    car.label(trigger, temperature .. " degrees")
end

--- car.sound(file, part, volume) -> boolean
-- Plays a .wav file at the position of the part. Your own files go into the folder scripts\BlurTriggers. An add-on car has its files in its folder audio. "doors/metal/open.wav" is the file metal\open.wav in the folder audio of the add-on doors. The volume 1 is usual.
-- Use: A horn, a click or a door.
on_key("F6", function()
    car.sound("click.wav", "Door Left", 0.6)
end)

--- car.loop(file, part, volume, pitch) -> boolean
-- Plays a .wav file again and again, without a pause, at the position of the part. The volume 0 stops it. The pitch 2 is one octave higher. To change the volume or the pitch, call the function again with the same file: the change is smooth. When the camera is not in the car, the sound is almost silent. BlurTriggers has the file fan.wav for this function.
-- Use: The fan of the climate control, or a warning that continues while a door is open.
local fan = 0
on_key("F6", function()
    fan = (fan + 1) % 4 -- 0 is off, and 1 to 3 are the speeds of the fan
    car.loop("fan.wav", "SteeringWheel", fan * 0.2, 0.8 + fan * 0.1)
end)

--- car.light(name, on) -> boolean
-- Sets a lamp in the cabin of your car to on (true) or off (false). Without true or false, the lamp changes: from off to on, or from on to off. You get true if the lamp is then on, and nil if your car has no lamp with this name. The name comes from the 3D model: the part e_CabinLight_Reading_Left is the lamp "Reading Left". BlurAddOns 0.18 is necessary. Its guide "Lamps in the cabin" shows how to make such a lamp.
-- Use: A reading lamp that a click sets to on, or a lamp that comes on when a door opens.
function lamp(part, event, amount, trigger)
    local is_on = car.light("Reading Left")
    car.label(trigger, is_on and "Light off" or "Light on") -- the text tells what the next click does
end

--- car.is_lit(name) -> boolean
-- Tells you if a lamp in the cabin of your car is on. You get nil if your car has no lamp with this name.
-- Use: Do something together with a lamp.
if car.is_lit("Reading Left") == false then
    notify("It is dark in here")
end

--@ Shared values

--- electrics.values
-- One table with the values of the car that you drive. Lua scripts, web pages, C++ plugins and triggers all read this table and write into it. It contains the numbers of the game, for example speed, kmh, revs, gear, throttle and health. It also contains the items that you can set to on or off, for example hazard, headlights, underglow and siren.
-- To make a new value, write to a new name: a number, a text, true, false or a table. nil removes a value. If more than one script writes to the same name, the last one counts. When you go into a different car, the table starts again. If you do not sit in a car, each value is nil. BlurAddOns 0.17 is necessary. Its guide "Shared values" has the full list.
-- Use: A dashboard that shows the result of a script, a menu for the lights, or a value for more than one script.
on_key("F6", function()
    electrics.values.underglow = true
    electrics.values.underglow_colour = "00A8FF"
    electrics.values.my_mode = { name = "night", level = 2 } -- a page reads this as electrics.values.my_mode.level
end)

--- electrics.toggle(name) -> boolean
-- Changes a value to true if it is false, 0 or nil. If not, it changes the value to false. You get the new value.
-- Use: Buttons and keys for the hazard lights, the underglow or the siren.
function hazard(part, event, amount, trigger)
    local is_on = electrics.toggle("hazard")
    car.label(trigger, is_on and "Hazard lights off" or "Hazard lights on")
end

--- electrics.all() -> table
-- Gives you a copy of all values that are in electrics.values at this moment. Use pairs() to go through it.
-- Use: See all values in the console: type show(electrics.all()).
for name, value in pairs(electrics.all()) do
    print(name, value)
end

--@ Music

--- music.track() -> table
-- Gives you the song of the race. track is its number, from 1, and count is the number of songs. title and artist are texts, and wave is its name in the files of the game. After music.skip(), you get the song that starts next. You get nil in the menus, while a race loads, and for a moment between two songs. If the artist is not known, artist is an empty text.
-- The plugin knows the titles of the 23 songs of the game. For a song that somebody added, it uses the name in the files: "Neon Harbour - Slow Comet" is the song "Slow Comet" by "Neon Harbour".
-- Use: A display in the car that shows the song.
local song = music.track()
if song then
    notify(song.title .. (song.artist ~= "" and " - " .. song.artist or "")) -- ~= means "is not"
    cef.screen("Dashboard"):send("song", song) -- the page gets it with BlurCef.on("song", song => ...)
end

--- music.skip(direction) -> boolean
-- music.skip(1) goes to the next song, and music.skip(-1) goes to the song before it. This is a function of the game itself. If you call it two or more times in a short time, it goes through the songs, and only the last one starts. You get false if no song of a race plays. To change the volume, use the variable tune["Audio.System.VolumeSettings.MusicVolume"], from 0 to 1.
-- Use: Buttons for the songs on a steering wheel.
on_key("F6", function()
    music.skip(1)
end)

--@ Web pages

--- cef.open(page, options) -> window
-- Opens a web page on top of the game. The plugin BlurCef is necessary. The page is an HTML file in the folder of your scripts. It can use pictures, styles and JavaScript, and also Vue or React. It cannot use the internet, thus put all its files into the same folder. If the script is in the same folder as the page, "menu.html" is sufficient. An add-on has its pages in its folder BlurCef, and "hud/clock.html" is the page clock.html of the add-on hud. Where the page is transparent, you see the game. The height of the screen is always 1080 pixels of the page.
-- The options are: mouse = true shows a pointer. keys = true gives all keys to the page. Without it, the page gets the keys only while the player writes into a text field. hidden = true does not show the window before window:show(). x, y, width and height are the area of the screen for the page.
-- Use: Menus, windows and displays of your own.

-- The file my menu\menu.html contains this button. It calls the function slow() below with the value 0.3:
--   <button onclick="BlurCef.call('slow', 0.3)">Slow motion</button>
local menu = cef.open("my menu/menu.html", { mouse = true, hidden = true })
on_key("F6", function()
    menu:toggle()
end)

function slow(factor)
    game_speed(factor)
end

--- window:show(), window:hide(), window:toggle()
-- Shows the window on top of the other windows, or hides it. A hidden page continues to get values, but it uses almost no power of the PC. window:toggle() shows a hidden window, and hides a window that shows. window:toggle() and window:is_shown() give you true if the window shows. window:close() closes the window permanently.
-- Use: A key for your menu, or a display that shows only in a race.
local hud = cef.open("my hud/hud.html", { hidden = true })
on_frame(function()
    hud:show(in_race()) -- show(true) shows it, and show(false) hides it
end)

--- window:send(name, value) -> boolean
-- Sends a value to the page: a number, a text, true, false or a table. In the page, BlurCef.on("name", value => ...) gets it. The page keeps the last value for each name, thus you can send a value before the page is ready. You get false if the window is closed.
-- Use: Show a value that only a script knows, for example the number of cars.

-- In the page:  BlurCef.on("cars", number => { document.title = `${number} cars`; });
local hud = cef.open("my hud/hud.html")
start(function()
    while true do
        hud:send("cars", Amax.GetNumVehicles())
        wait(500) -- two times each second
    end
end)

--- window:on(name, function)
-- Runs your function each time the page calls BlurCef.send("name", value). The function gets the value, and it can use wait().
-- Use: Sliders and switches that send each change. If a button must only run a function, BlurCef.call() in the page is shorter.

-- In the page:  slider.oninput = () => BlurCef.send("gravity", Number(slider.value));
local menu = cef.open("my menu/menu.html", { mouse = true })
menu:on("gravity", function(value)
    tune["Vehicle.Gravity"] = value
end)

--- window:on_show(function)
-- Runs your function each time the window shows (true) or hides (false). The script, the page or the Escape key can be the cause.
-- Use: Slow motion while your menu is open.
local menu = cef.open("my menu/menu.html", { mouse = true, keys = true, hidden = true })
menu:on_show(function(is_shown)
    game_speed(is_shown and 0.1 or 1) -- 0.1 while the menu shows, and 1 after that
end)

--- cef.screen(name) -> screen
-- Gives you a display in the car of the player that shows a web page. The file BlurCef.json of the car contains its name. Without a name, you get each display of the car. send() and on() are the same as for a window. If the car has no such display, send() gives you false.
-- Use: Change the view of the dashboard with a key, or with a click of BlurTriggers.
local dash, view = cef.screen("Dashboard"), 0
on_key("F6", function()
    view = (view + 1) % 3 -- 0, 1, 2, and then 0 again
    dash:send("view", view)
end)

--@ In a web page

--- BlurCef.call(name, ...)
-- In JavaScript: runs a function of the script that opened the page, and waits for its result. "garage.paint" is the function paint in the table garage, or in your script garage.lua. "roadster/roof.open" is the function open in the script roof.lua of the add-on roadster. If there is an error in the script, you get it as an error in JavaScript.
-- Use: Buttons that do something, and pages that get data from a script.

-- In the page:  const names = await BlurCef.call("my_cars", 5);
local menu = cef.open("my menu/menu.html", { mouse = true })
function my_cars(most)
    local names = {}
    for i, car in ipairs(addon_cars()) do
        if i <= most then -- 5, from the page
            names[i] = car.pack
        end
    end
    return names
end

--- BlurCef.on(name, listener), BlurCef.send(name, value)
-- In JavaScript: BlurCef.on() runs a function each time the script sends a value with window:send(). If there is a value, the function also runs immediately. BlurCef.off() stops this. BlurCef.send() sends a value to window:on() in the script.
-- Use: Values that change again and again.

-- In the page:
--   BlurCef.on("title", text => { document.querySelector("h1").textContent = text; });
--   BlurCef.send("ready", true);
local menu = cef.open("my menu/menu.html")
menu:on("ready", function()
    menu:send("title", "Hello from " .. script_name)
end)

--- BlurCef.on("car", car => ...)
-- In JavaScript: gives you the values of the car for each frame, without a script. car.speed is in meters each second: multiply it by 3.6 for km/h, or by 2.237 for mph. car.revs is the engine speed, and car.revLimit is its maximum. car.gear is -1 for reverse. car.throttle and car.brake are 0 to 1, and car.steering is -1 (left) to 1 (right). car.g is a list with the forces on the car: right, up, forward. car.engine, car.lights, car.highBeam, car.handbrake and car.onGround are true or false. car.car is the number of the car.
-- From BlurCef 0.3, car.place is the position in the world: a list with x, y and z in meters. y is the height. car.heading is the direction of the car in degrees: 0 is up on the map, and 90 is right. Your function also gets the seconds that passed in the game, for example to measure a sprint: (car, seconds) => ...
-- Use: Speedometers and other instruments.

-- In the page:  BlurCef.on("car", car => { speed.textContent = Math.round(car.speed * 3.6); });
local gauges = cef.open("my gauges/gauges.html")

--- BlurCef.on("map", map => ...)
-- In JavaScript: gives you the roads of the race, as on the map of the game. Your function runs one time for each race. If you open the page during a race, it runs immediately. map.roads is a list of areas. Each area is a list of its corners: [x, z, x, z, ...], in meters, in the same world as car.place. map.start is the line where a lap starts, and map.name is the name of the route. If the game has no map, map is null. BlurCef 0.3 is necessary.
-- Use: A map in the dashboard, or a large map on the screen.

-- In the page, with <svg viewBox="-200 -200 400 400"><path id="roads"/></svg>. On the map, a larger z is up. In a picture, a larger y is down, thus the scale is -1:
--   BlurCef.on("map", map => roads.setAttribute("d", (map?.roads ?? []).map(corners => `M${corners.join(" ")}Z`).join("")));
--   BlurCef.on("car", ({ place: [x, , z], heading }) => roads.setAttribute("transform", `rotate(${-heading}) translate(${-x} ${z}) scale(1 -1)`));
local map = cef.open("my map/map.html", { x = 40, y = 40, width = 400, height = 400 })

--- electrics.on(name, listener), electrics.values, electrics.toggle(name)
-- In JavaScript: the same values as in scripts. electrics.values.kmh reads a value. electrics.values.boost = 0.8 writes a value, and delete electrics.values.boost removes it. electrics.on() runs a function each time the value changes. If there is a value, the function also runs immediately. electrics.off() stops this. electrics.toggle() changes false to true, and true to false. BlurCef 0.4 and BlurAddOns 0.17 are necessary.
-- Use: Warning lights, instruments, and buttons for the lights of the car.

-- In the page:
--   electrics.on("hazard", isOn => { button.classList.toggle("on", isOn); });
--   button.onclick = () => electrics.toggle("hazard");
local menu = cef.open("my menu/menu.html", { mouse = true })

--- BlurCef.hide()
-- In JavaScript: hides the window, and gives the mouse and the keys back to the game. The script can show the window again. In a window with keys = true, the Escape key does the same. This is not so if the page uses the Escape key itself.
-- Use: The button that closes your window.

-- In the page:  <button onclick="BlurCef.hide()">Close</button>
local menu = cef.open("my menu/menu.html", { mouse = true, keys = true })
on_key("F6", function()
    menu:show()
end)

--@ Files and other scripts

--- use(script) -> table
-- Gives you the functions and the values of a different script. use("garage.lua").paint("red") runs its function paint. If this script does not run, it starts immediately. It also starts if the character _ at the start of its name sets it to off. The extension .lua is not necessary.
-- use("roadster/roof.lua") is the script roof.lua in the folder lua of the add-on roadster. use("roadster/tools/maths.lua") is a script in the folder tools in this folder. A script of an add-on always has fewer permissions than your own scripts.
-- If there is no add-on in the name, it is the script in the same folder as your script. If there is none, it is the script in the folder lua of your add-on, and then the script in scripts\BlurScriptHook.
-- Use: Put functions for more than one script into one file. An add-on can also use the functions of a different add-on.

-- In garage.lua:  function paint(colour) notify("Now it is " .. colour) end
local garage = use("garage.lua")
garage.paint("red")

--- files.list(folder) -> table
-- Gives you the names of all files in a folder, and in the folders in it. All files that scripts, plugins and add-ons share are in one tree. The plugin BlurAddOns makes this tree in memory. It does not copy a file, and it does not open a .pak file on your disk.
-- "animations/roadster" has the clips of the add-on roadster. "lua", "audio" and "BlurCef" are the other types of files. "roadster" has all files of this add-on, as they are in its folder or in its .pak file. files.list() without a folder gives you all files.
-- Do not call it in on_frame(), because it is slow with many add-ons: some milliseconds for each call. BlurAddOns 0.17 is necessary. In an online session, the tree is empty.
-- Use: Find out which add-ons have files for your script.
for _, place in ipairs(files.list("animations")) do
    print(place)
end

--- files.exists(name, kind) -> boolean
-- true if there is such a file. "roadster/roadster.bin" is a file of the add-on roadster, and "roadster/ui/data/roadster.bpr" is a file in its folders. If you write the second value, the name has the same meaning as for the plugins: if files.exists("roof.cycle", "animations") is true, car.animate("roof.cycle") finds a clip.
-- files.find(name, kind) gives you the full name of the file, or nil.
-- All functions for files look in this sequence: 1. the folder of your script, 2. your add-on, 3. your own files, 4. a different add-on, if its name is in front. In your add-on, "animations/roof.cycle" is the clip of your add-on. The name of the add-on is not necessary.
-- With the character / in front, the name starts at the top of the tree: "/lua/roof.lua" is always your own script in scripts\BlurScriptHook.
-- Use: Do something only if a different add-on is there.
if files.exists("roadster/roof.lua", "lua") then
    print("The add-on roadster has a script for its roof")
end

--- files.read(name, kind) -> text
-- Gives you all the text of a file, or nil if there is no such file. The maximum is 4 MB for each file. A script cannot write files.
-- files.read("notes.txt") reads the file in the folder of your script, or the file in your add-on.
-- Use: Read settings and lists from a text file of your add-on.
local notes = files.read("roadster/notes.txt")
for line in (notes or ""):gmatch("[^\r\n]+") do -- each line of the text
    print(line)
end

--@ The console

--- reload()
-- Loads all scripts again. Type reload or reload() in the console after you change a script. The button "Reload all" on the page Scripts does the same.
-- The command scripts shows all scripts that the plugin finds, and also the scripts of add-ons. It tells you when each of them starts.
-- Use: Change a script while the game runs, and try it immediately. You do not have to start the game or the race again.

-- This is a command of the console. In a script, it is not necessary.
command("changed", function()
    print("Type reload() to load the scripts again")
end, "tells how to load the scripts again")

--- print(...)
-- Writes into the console (F8) and into the file BlurScriptHook.log.
-- Use: See what your script does.
print("Cars:", Amax.GetNumVehicles())

--- show(table, depth)
-- Writes a table with all its values into the console. Without a depth, it shows three levels of tables in tables.
-- Use: See the result of a function that gives you a table. The console does this automatically.
show(SinglePlayer.GameInfo())

--- command("word", function, help)
-- Adds your own command to the console. The function gets a list of the words that the player typed after the command. The command help shows the last text.
-- Use: Commands that get a number or a name.
command("laps", function(words)
    tune["Cheats.NumEventLaps"] = tonumber(words[1]) or 0 -- words[1] is the first word after laps
    print("Laps in the next race:", tune["Cheats.NumEventLaps"])
end, "sets the number of laps of the next race: laps 10")

--- script_name
-- The file name of the script that runs.
-- Use: Messages, if you have more than one script.
print(script_name .. " is ready")
