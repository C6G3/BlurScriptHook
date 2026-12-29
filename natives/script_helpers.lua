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

--@ Your car

--- car.open(part, degrees, seconds, sound) -> boolean
-- Opens a door, a lid or a window of your car, with the plugin BlurTriggers. Parts are called as in BlurTriggers.ini: "Door Left", "Bonnet", "Boot", "Window Right", "Mirror Left" and so on. What you leave out is as usual for such a part; "" in place of a sound is silence. Returns false when your car hasn't got the part, or when there is no car.
-- Use: A key of your own for a door.
on_key("F6", function()
    car.open("Door Left", 65, 0.8, "door open.wav")
end)

--- car.close(part, seconds, sound) -> boolean
-- Shuts it again, however it was opened. It also fastens what car.loosen() or a crash has loosened.
-- Use: Everything shut before you drive on.
for _, part in ipairs({ "Door Left", "Door Right", "Bonnet", "Boot" }) do
    car.close(part)
end

--- car.toggle(part, degrees, seconds) -> boolean
-- Opens it when it is shut, and shuts it when it is open. Returns true when it opens.
-- Use: A trigger of BlurTriggers with the lines Script= (the name of your file) and Function=door runs this function with every click. It gets the part, what was done ("left", "right", "middle", "wheel" or "key"), how far the wheel was turned, and the name of the trigger.
function door(part, event, amount, trigger)
    if car.toggle(part) then
        notify(trigger .. " opens")
    end
end

--- car.usual(part, event, amount) -> boolean
-- What a trigger with Function=open does: a click opens the part or shuts it, and the wheel moves it bit by bit, by so many notches.
-- Use: In a function for a trigger, when something has to happen in addition.
function door(part, event, amount)
    car.usual(part, event, amount)
    if event == "left" then
        draw_text(0.5, 0.5, "Mind your fingers", { align = "centre" })
    end
end

--- car.slide(part, right, up, forward, seconds, sound) -> boolean
-- Moves a part in a straight line, by so many metres. One hears the sound for as long as it moves.
-- Use: Windows, or a rear wing that comes up.
car.slide("Window Left", 0, -0.2, 0, 1)

--- car.loosen(part, degrees, sound) -> boolean
-- Lets go of a part. The game's own physics swing it while you drive, up to so many degrees. car.close() fastens it.
-- Use: Driving with a door that isn't quite shut.
car.loosen("Door Right", 40)

--- car.position(part) -> number
-- How far a part is open at the moment, from 0 to 1, or nil when your car hasn't got it. car.is_open(part) says whether it is open or on its way there.
-- Use: Waiting until something is open.
car.open("Bonnet")
while (car.position("Bonnet") or 1) < 1 do
    wait(0)
end
notify("The bonnet is open")

--- car.animate(clip, to, seconds, sound) -> number
-- Plays a clip that your car brings along in its folder animations: a movement of its parts, such as a roof that folds itself away. to is 1 for its end, 0 for its beginning, or anything in between. Without it, a clip that has been played goes back, and any other one goes to its end. What else you leave out is as in the clip; one hears the sound for as long as something moves. Returns where it goes, or false when your car has no such clip. Clips are .cycle files, as the game has them itself for its trucks and diggers.
-- Use: A roof that a trigger of BlurTriggers opens and shuts, and that the wheel moves bit by bit.
function roof(part, event, amount)
    if event == "wheel" then
        car.animate("roof.cycle", car.animation("roof.cycle") + amount / 8)
    else
        car.animate("roof.cycle", nil, 2.5, "roof motor.wav")
    end
end

--- car.animation(clip) -> number
-- How far a clip has been played at the moment, from 0 to 1, or nil when your car hasn't got it.
-- Use: A warning for those who forget to shut the roof.
if (car.animation("roof.cycle") or 0) > 0 then
    notify("Your roof is open")
end

--- car.now() -> table
-- What the car you sit in does at this moment, or nil when there is none. speed (metres per second), kmh, revs, rev_limit, gear (-1 is reverse), throttle and brake (0 to 1), steering, hands (how far the driver has turned the steering wheel, in degrees to the right), seconds (of the game: they pass slower in slow motion), and g, a list: to the right, up, forward. engine, lights, high_beam, handbrake and on_ground are true or false.
-- Use: Anything that follows the car: a needle, a gauge of your own, a message at 300 km/h.
on_frame(function()
    local now = car.now()
    if now and now.kmh > 300 then
        draw_text(0.45, 0.8, string.format("%.0f km/h", now.kmh))
    end
end)

--- car.turn(part, degrees, point, direction) -> boolean
-- Turns a part of your car by so many degrees from where it sits, and holds it there until you say something else. point and direction are the line it turns around: a place in the car, in metres from its middle (to the right, up, forward), and which way the line goes. Seen against that direction, more degrees are further to the right. Without them it is the line you named last, or that of the part's hinge. Returns false when your car has no such part. New cars can have parts with names of their own, such as "Needle Speed".
-- Use: The needle of a speedometer, a fan, a wing that leans into the wind. From on_frame it moves all the time.
on_frame(function()
    local now = car.now()
    if now then
        car.turn("Wing BackLeft", now.brake * 25, { 0, 0.75, -2.1 }, { 1, 0, 0 })
    end
end)

--- car.shift(part, right, up, forward) -> boolean
-- Moves a part of your car by so many metres from where it sits, and holds it there. It goes together with car.turn. Returns false when your car has no such part.
-- Use: An engine that shakes, a wing that rises. scripts\BlurScriptHook\living_cars.lua shows it.
on_frame(function(seconds)
    local now = car.now()
    if now then
        car.shift("Engine Block", 0, 0.001 * math.sin(now.seconds * 60), 0)
    end
end)

--- car.label(trigger, text, text2, ...) -> boolean
-- What the bubble of a trigger says from now on, a text for each thing one can do there. trigger is its name in BlurTriggers.ini. Without texts it says again what stands there. Returns false when there is no such trigger.
-- Use: A knob whose bubble says what it is set to.
local warmth = 21
function knob(part, event, amount, trigger)
    warmth = warmth + (amount > 0 and 0.5 or -0.5)
    car.label(trigger, warmth .. " degrees")
end

--- car.sound(file, part, volume) -> boolean
-- Plays a .wav file from the place where the part is. BlurTriggers brings some; your own go into scripts\BlurTriggers, and an add-on car brings its own in its folder audio. 1 is as loud as usual.
-- Use: A horn, a click, a door.
on_key("F6", function()
    car.sound("click.wav", "Door Left", 0.6)
end)

--- car.loop(file, part, volume, pitch) -> boolean
-- Lets a .wav file go on, again and again and without a gap, from the place where the part is, until you say something else about the same file. volume 0 ends it, and pitch 2 is an octave higher. Every change comes softly, and from outside the car one hardly hears it. BlurTriggers brings fan.wav for this.
-- Use: The fan of the climate, a hum, a warning that goes on until somebody shuts the door.
local fan = 0
on_key("F7", function()
    fan = (fan + 1) % 4 -- off, and three speeds
    car.loop("fan.wav", "SteeringWheel", fan * 0.2, 0.8 + fan * 0.1)
end)

--- car.light(name, on) -> boolean
-- Switches a light in the cabin of your car: on with true, off with false, and without either the other way round. Returns whether it is on afterwards, or nil when your car has no light of this name. New cars can have such lights; their names stand in the car's BlurAddOns.ini. It needs BlurAddOns 0.16.
-- Use: A reading lamp that a click switches on, light that comes when a door opens.
function lamp(part, event, amount, trigger)
    local is_on = car.light("Reading Left")
    car.label(trigger, is_on and "Light off" or "Light on")
end

--- car.is_lit(name) -> boolean
-- Whether a light in the cabin of your car is on now, or nil when your car has none of this name.
-- Use: Something that goes along with a light.
if car.is_lit("Arc") == false then
    notify("It is dark in here")
end

--@ Music

--- music.track() -> table
-- The song of the race that plays now, or the one that is about to start after music.skip(): track (from 1), count (how many there are), title, artist, cover, and wave, its name in the game's files. nil in the menus, while a race loads, and for a moment between two songs. artist is "" when nobody knows it. cover is the song's picture as an address that a web page can show as it is, in <img src>, or nil.
-- The game's own 23 songs have their titles, but no covers. For a song that was added the plugin looks beside the game's songs, in cache\root_streaming.pak: songs\<wave>.jpg is its cover, and songs\<wave>.json says {"title": "...", "artist": "..."}. Without that it takes the title that a music mod shows in the race, or else the name in the game's files.
-- Use: A display in the car that shows the song.
local song = music.track()
if song then
    notify(song.title .. (song.artist ~= "" and " - " .. song.artist or ""))
    cef.screen("Dashboard"):send("song", song) -- for BlurCef.on("song", song => ...) in the page
end

--- music.skip(direction) -> boolean
-- music.skip(1) goes to the next song, as when one ends; music.skip(-1) goes back to the one before. Returns false when no song of a race plays. It is what the game does itself, so it needs no music mod; with one, the songs come in the order of its list. Somebody who clicks several times in a row hears only the last one start. How loud the music is stays a tuning variable: tune["Audio.System.VolumeSettings.MusicVolume"], from 0 to 1, over what the player chose in the options.
-- Use: Buttons for the songs on a steering wheel.
on_key("F6", function()
    music.skip(1)
end)

--@ Web pages

--- cef.open(page, options) -> window
-- Opens a web page over the game's picture, with the plugin BlurCef. The page is a file in HTML in the folder of your scripts, and it can bring pictures, styles and JavaScript. Vue, React and the like work as well, as files beside the page: pages have no internet. Where it is clear one sees the game. A picture always has 1080 px of the page from top to bottom, whatever the screen has. The options: mouse = true gives the player a pointer for it, keys = true gives the page all keys (otherwise it gets them only while somebody writes into a text field), hidden = true waits for window:show(), and x, y, width and height choose a part of the picture.
-- Use: Menus, windows and a HUD of your own that look as good as a web page.

-- The file my menu\menu.html has this in it:
--   <button onclick="BlurCef.call('slow', 0.3)">Slow motion</button>
local menu = cef.open("my menu/menu.html", { mouse = true, hidden = true })
on_key("F6", function()
    menu:toggle()
end)

function slow(factor)
    game_speed(factor)
end

--- window:show(), window:hide(), window:toggle()
-- Shows the window on top of the others, or takes it away. A hidden page goes on listening, but costs nothing. toggle() returns whether it is shown now, and so does window:is_shown(). window:close() ends it for good.
-- Use: A key for your menu, and a HUD that is only there in a race.
local hud = cef.open("my hud/hud.html", { hidden = true })
on_frame(function()
    hud:show(in_race())
end)

--- window:send(name, value) -> boolean
-- Tells the page something: a number, a text, true or false, or a table of them. In the page, BlurCef.on("name", value => ...) hears it. The page keeps the newest value under each name, so you can send before it is there. Returns false when the window is closed.
-- Use: Showing what only a script knows, such as your place in the race.

-- In the page:  BlurCef.on("cars", number => { document.title = `${number} cars`; });
local hud = cef.open("my hud/hud.html")
start(function()
    while true do
        hud:send("cars", Amax.GetNumVehicles())
        wait(500)
    end
end)

--- window:on(name, function)
-- Runs your function whenever the page says BlurCef.send("name", value). It gets the value and may use wait().
-- Use: Sliders and switches that tell you every change. For a button that runs a function, BlurCef.call() in the page is shorter.

-- In the page:  slider.oninput = () => BlurCef.send("gravity", Number(slider.value));
local menu = cef.open("my menu/menu.html", { mouse = true })
menu:on("gravity", function(value)
    tune["Vehicle.Gravity"] = value
end)

--- window:on_show(function)
-- Runs your function whenever the window appears (true) or goes (false), whoever did that: your script, the page itself, or the player with Escape.
-- Use: Slowing the game down for as long as your menu is open.
local menu = cef.open("my menu/menu.html", { mouse = true, keys = true, hidden = true })
menu:on_show(function(is_shown)
    game_speed(is_shown and 0.1 or 1)
end)

--- cef.screen(name) -> screen
-- A screen or dial in the player's car that shows a web page. Its add-on calls it by a name; without one it is any of them. send() and on() are as for a window. While he drives a car without such a screen, send() returns false.
-- Use: Another view on the dashboard, with a key or with a click of BlurTriggers.
local dash, view = cef.screen("Dashboard"), 0
on_key("F6", function()
    view = (view + 1) % 3
    dash:send("view", view)
end)

--@ In a web page

--- BlurCef.call(name, ...)
-- In JavaScript: runs a function of the script that has opened the page, and waits for what it returns. "garage.paint" is the function paint in a table garage, or that in garage.lua, another one of your scripts. What goes wrong in Lua arrives as an error.
-- Use: Buttons that do something, and pages that ask your script for something.

-- In the page:  const names = await BlurCef.call("my_cars", 5);
local menu = cef.open("my menu/menu.html", { mouse = true })
function my_cars(most)
    local names = {}
    for i, car in ipairs(addon_cars()) do
        if i <= most then
            names[i] = car.pack
        end
    end
    return names
end

--- BlurCef.on(name, listener), BlurCef.send(name, value)
-- In JavaScript: hears what window:send() says, at once when there is something already, and tells window:on() something. BlurCef.off() ends the listening.
-- Use: Everything that comes again and again.

-- In the page:
--   BlurCef.on("title", text => { document.querySelector("h1").textContent = text; });
--   BlurCef.send("ready", true);
local menu = cef.open("my menu/menu.html")
menu:on("ready", function()
    menu:send("title", "Hello from " .. script_name)
end)

--- BlurCef.on("car", car => ...)
-- In JavaScript: the numbers of the player's car, as often as the game draws, without any script. car.speed is in metres per second (times 3.6 is km/h, times 2.237 mph). The others: revs, revLimit, gear (-1 is reverse), throttle, brake (0 to 1), steering (-1 to 1), g (a list: how hard it is pushed to the right, up and ahead), engine, lights, highBeam, handbrake, onGround (true or false) and car (its number). Since BlurCef 0.3 also place (a list: where it is in the world, x, y and z in metres, y is the height) and heading (where its front points, in degrees: 0 is up on the map, 90 to the right). The listener also gets the seconds that have passed in the game, for sprint times: (car, seconds) => ...
-- Use: Speedometers and other instruments.

-- In the page:  BlurCef.on("car", car => { speed.textContent = Math.round(car.speed * 3.6); });
local gauges = cef.open("my gauges/gauges.html")

--- BlurCef.on("map", map => ...)
-- In JavaScript: the roads of this race, as on the map in the corner of the screen. It comes once for each race, also to a page that is opened later. map.roads is a list of pieces that lie side by side, each a list of its corners: [x, z, x, z, ...], in metres in the world, as car.place. map.start is the line where a lap begins, in the same way, and map.name the route. Where the game has no map it is null. It needs BlurCef 0.3.
-- Use: A map in the dashboard, a larger one over the game.

-- In the page, with <svg viewBox="-200 -200 400 400"><path id="roads"/></svg>. z is up on the map, and in a picture down is more:
--   BlurCef.on("map", map => roads.setAttribute("d", (map?.roads ?? []).map(corners => `M${corners.join(" ")}Z`).join("")));
--   BlurCef.on("car", ({ place: [x, , z], heading }) => roads.setAttribute("transform", `rotate(${-heading}) translate(${-x} ${z}) scale(1 -1)`));
local map = cef.open("my map/map.html", { left = 40, top = 40, width = 400, height = 400 })

--- BlurCef.hide()
-- In JavaScript: takes the window away and gives mouse and keys back to the game. The script can show it again. Escape does the same in a window with keys = true, unless the page wants that key for itself.
-- Use: The button that closes your window.

-- In the page:  <button onclick="BlurCef.hide()">Close</button>
local menu = cef.open("my menu/menu.html", { mouse = true, keys = true })
on_key("F6", function()
    menu:show()
end)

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

--- use(script) -> table
-- What another of your scripts has made: use("garage.lua").paint("red") runs its function paint. That script is loaded first when it isn't there yet, also when a _ in front of its name switches it off. A script that comes with a new car can use the others of this car.
-- Use: Functions that several scripts share stand in one file.

-- In garage.lua:  function paint(colour) notify("Now it is " .. colour) end
local garage = use("garage.lua")
garage.paint("red")

--- script_name
-- The file name of the running script.
-- Use: Messages when you have several scripts.
print(script_name .. " is ready")
