-- BlurScriptHook: runs once inside the game's own Lua when the plugin starts. It provides
-- everything scripts and the console can use besides the natives of the game.
--
-- host        functions of the plugin, written in C++ (see ScriptHost.cpp)
-- libraries   the names of the tables with natives: "Amax", "GameData", ...

local host, libraries = ...
local game = _G

local ipairs, next, pairs, select, tostring, tonumber, type, unpack = ipairs, next, pairs, select, tostring, tonumber, type, unpack
local error, getmetatable, pcall, rawset, setfenv, setmetatable, xpcall = error, getmetatable, pcall, rawset, setfenv, setmetatable, xpcall
local loadstring, traceback = loadstring, debug.traceback
local concat, sort, remove = table.concat, table.sort, table.remove
local char, format, rep = string.char, string.format, string.rep
local huge, max, min = math.huge, math.max, math.min
local create, resume, running, status, yield = coroutine.create, coroutine.resume, coroutine.running, coroutine.status, coroutine.yield

local INFO, INPUT, RESULT, WARNING, ERROR = 0, 1, 2, 3, 4

local function pack(...)
    return { n = select("#", ...), ... }
end

-- What every script and the console see. Names that aren't here come from the game itself.
local api = setmetatable({ game = game }, { __index = game })


-- Text -------------------------------------------------------------------------------------

local function ordered_keys(value)
    local keys = {}
    for key in pairs(value) do
        keys[#keys + 1] = key
    end
    sort(keys, function(a, b)
        local kind_a, kind_b = type(a), type(b)
        if kind_a ~= kind_b then
            return kind_a < kind_b
        elseif kind_a == "number" or kind_a == "string" then
            return a < b
        end
        return tostring(a) < tostring(b)
    end)
    return keys
end

local function describe(value, depth, indent, above)
    if type(value) == "string" then
        return '"' .. value .. '"'
    elseif type(value) ~= "table" then
        return tostring(value)
    elseif above[value] then
        return "(the same table again)"
    end
    local keys = ordered_keys(value)
    if #keys == 0 then
        return "{}"
    elseif depth == 0 then
        return "{ " .. #keys .. " more }"
    end
    above[value] = true
    local lines = { "{" }
    for i, key in ipairs(keys) do
        if i > 80 then
            lines[#lines + 1] = indent .. "    ... and " .. (#keys - 80) .. " more"
            break
        end
        lines[#lines + 1] = indent .. "    " .. tostring(key) .. " = " .. describe(value[key], depth - 1, indent .. "    ", above)
    end
    above[value] = nil
    lines[#lines + 1] = indent .. "}"
    return concat(lines, "\n")
end

function api.print(...)
    local parts = {}
    for i = 1, select("#", ...) do
        parts[i] = tostring((select(i, ...)))
    end
    host.print(concat(parts, "  "), INFO)
end

-- Writes a table with everything in it to the console.
function api.show(value, depth)
    host.print(describe(value, depth or 3, "", {}), INFO)
end


-- Natives ----------------------------------------------------------------------------------

-- Amax, GameData... as scripts see them: the game's own functions, but one that crashes gives an
-- error message instead of ending the game.
for _, library in ipairs(libraries) do
    api[library] = setmetatable({}, {
        __index = function(proxy, name)
            local value = game[library] and game[library][name]
            local full_name = library .. "." .. tostring(name)
            if type(value) == "function" then
                local guarded = host.guard(value, full_name)
                if guarded ~= value then -- a hook in its place comes back as it is, and may go away again
                    rawset(proxy, name, guarded)
                end
                value = guarded
            elseif value == nil then
                local similar = host.suggest(full_name)
                error(full_name .. " doesn't exist" .. (similar and (". Did you mean " .. similar .. "?") or ""), 2)
            end
            return value
        end,
        __newindex = function(_, name)
            error("to change what " .. library .. "." .. tostring(name) .. " does, use hook()", 2)
        end,
    })
end


-- Tuning variables ---------------------------------------------------------------------------

-- tune["Vehicle.Gravity"] reads a variable, tune["Vehicle.Gravity"] = -4 changes it.
api.tune = setmetatable({
    find = host.tune_find,   -- tune.find("gravity") -> list of names
    reset = host.tune_reset, -- tune.reset("Vehicle.Gravity"), or tune.reset() for all of them
    run = host.tune_run,     -- tune.run("Perks.Gift.Any.GrantPerk") runs a developer command
    save = host.tune_save,   -- keeps all changes for the next start
}, {
    __index = function(_, name) return host.tune_get(name) end,
    __newindex = function(_, name, value) host.tune_set(name, value) end,
})


-- game_speed(0.3) is slow motion, game_speed(1) normal; game_speed() tells how fast the game runs.
function api.game_speed(factor)
    return host.game_speed(tonumber(factor))
end

-- The cars that another plugin, BlurAddOns, has brought into the game: a list of { id = number, pack = "name of the
-- add-on" }. GameData.GetVehicle(id) tells more about one, Amax.LoadCar(id) shows it in the menu.
function api.addon_cars()
    return game.addon_cars and game.addon_cars() or {}
end

-- true while a race is on the screen, also when it is paused.
function api.in_race()
    local ok, screen = pcall(api.UIScreen.GetCurrentScreen)
    return ok and type(screen) == "string" and screen:lower():find("ingame", 1, true) ~= nil
end


-- Your car: doors, lids, windows and so on, with the plugin BlurTriggers --------------------------

local named_file -- the clip or the sound that a script means by a name, see "Files"

-- Parts are called as in BlurTriggers.json: "Door Left", "Bonnet", "Window Right"... What you leave out is as usual for such a
-- part. Where your car hasn't got it, or there is no car now, these return false. A sound or a clip can be one of your own, or
-- one that an add-on brings: "doors/metal/open.wav".
api.car = {
    -- car.open("Door Left", 65, 0.8, "door open.wav"): so many degrees, in so many seconds, with this sound. "" is silence.
    open = function(part, degrees, seconds, sound)
        return host.move_part(part, degrees and "open " .. degrees or "", 1, seconds or 0, named_file("audio", sound))
    end,

    -- car.slide("Window Left", 0, -0.3, 0, 1.5, "window.wav"): so many metres to the right, up and forward.
    slide = function(part, right, up, forward, seconds, sound)
        return host.move_part(part, format("slide %f %f %f", right or 0, up or 0, forward or 0), 1, seconds or 0, named_file("audio", sound))
    end,

    -- car.loosen("Door Left", 65): lets go of it. It swings while you drive, up to so many degrees.
    loosen = function(part, degrees, sound)
        return host.move_part(part, "loosen " .. (degrees or 65), 1, 0, named_file("audio", sound))
    end,

    -- car.close("Door Left", 0.8, "door close.wav"): shuts it again, however it was opened.
    close = function(part, seconds, sound)
        return host.move_part(part, "", 0, seconds or 0, named_file("audio", sound))
    end,

    -- car.usual("Door Left", event, amount): what "function": "open" does in BlurTriggers.json. A click opens the part or shuts it,
    -- and the wheel moves it bit by bit.
    usual = function(part, event, amount)
        return host.use_part(part, event == "wheel", amount or 1)
    end,

    -- car.position("Door Left"): how far it is open now, from 0 to 1. nil when your car hasn't got it.
    position = function(part)
        return (host.part_position(part))
    end,

    -- car.is_open("Door Left"): whether it is open, or opening.
    is_open = function(part)
        local _, aim = host.part_position(part)
        return aim ~= nil and aim > 0.5
    end,

    -- car.sound("click.wav", "Door Left", 0.8): plays a .wav file from where the part is, so loud.
    sound = function(file, part, volume)
        return host.part_sound(named_file("audio", file), part, volume or 1)
    end,

    -- car.loop("fan.wav", "SteeringWheel", 0.4, 1.1): the same sound again and again, without a gap, from where the part is: a fan, say. It stays so
    -- until you say something else about this file, and with 0 it ends. The last number is how high it sounds: 2 is an octave higher. Every
    -- change comes softly, and from outside the car one hardly hears it.
    loop = function(file, part, volume, pitch)
        return host.loop_sound(named_file("audio", file), part, volume or 1, pitch or 1)
    end,

    -- car.animation("roof.cycle"): how far a clip of your car has been played, from 0 to 1. nil when it has none of this name.
    animation = function(clip)
        return (host.clip_position(named_file("animations", clip)))
    end,
}

-- car.animate("roof.cycle", 1, 2.5, "motor.wav"): plays a clip that your car brings along to its end, or back to its beginning with 0, or to
-- anywhere in between. In so many seconds, otherwise as long as it is; and one hears the sound for as long as it moves. Without a number a clip
-- that has been played goes back, and any other one to its end. Returns where it goes, or false when your car has no such clip.
function api.car.animate(clip, to, seconds, sound)
    clip = named_file("animations", clip)
    local _, aim = host.clip_position(clip)
    if not aim then
        return false
    end
    to = max(0, min(1, to or (aim > 0.5 and 0 or 1)))
    return host.play_clip(clip, to, seconds or 0, named_file("audio", sound)) and to
end

-- car.turn("Needle Speed", 90, { -0.39, 0.47, 0.79 }, { 0, 0.33, -0.94 }): turns a part by so many degrees from where it sits, around a line through
-- this point of your car, in this direction, and holds it there until you say something else: from on_frame, say, for a needle or a fan. Places
-- are metres from the middle of the car: to the right, up, forward. Seen against the direction of the line, more is further to the right.
-- Without a line it is the one you named last, or that of the part's hinge. Names of parts that only add-on cars have work as well: "Engine Block".
function api.car.turn(part, degrees, point, direction)
    local line = point and { point[1], point[2], point[3], unpack(direction or { 0, 1, 0 }) }
    return host.hold_part(part, degrees or 0, line)
end

-- car.shift("Engine Block", 0, 0.002, 0): moves a part by so many metres to the right, up and forward from where it sits, and holds it there.
-- car.turn and car.shift go together.
function api.car.shift(part, right, up, forward)
    return host.hold_part(part, nil, nil, { right or 0, up or 0, forward or 0 })
end

-- car.label("Knob 1", "Temperature", "Recirculate air"): what the bubble of a trigger says from now on, a text for each thing one can do there. Without
-- texts it says again what BlurTriggers.json has.
function api.car.label(trigger, ...)
    local texts = { ... }
    for i = 1, select("#", ...) do
        texts[i] = tostring(texts[i] or "")
    end
    return host.label_trigger(trigger, concat(texts, "\n"))
end

-- local now = car.now(): what the car you sit in does at this moment, or nil when there is none: now.speed (metres per second), now.kmh, now.revs,
-- now.rev_limit, now.gear (-1 is reverse), now.throttle, now.brake (0 to 1), now.steering, now.hands (how far the driver has turned the steering
-- wheel, in degrees, to the right), now.engine, now.lights, now.high_beam, now.handbrake, now.on_ground (true or false), now.g ({ to the right,
-- up, forward }), now.seconds (of the game: they pass slower in slow motion).
function api.car.now()
    local n = host.car_numbers()
    return n and {
        speed = n[1], kmh = n[1] * 3.6, revs = n[2], rev_limit = n[3], gear = n[4], throttle = n[5], brake = n[6], steering = n[7], hands = n[8],
        engine = n[9] > 0, lights = n[10] > 0, high_beam = n[11] > 0, handbrake = n[12] > 0, on_ground = n[13] > 0,
        g = { n[14], n[15], n[16] }, seconds = n[17],
    }
end

-- car.toggle("Door Left", 65, 0.8): opens it when it is shut, and the other way round. Returns whether it opens.
function api.car.toggle(part, degrees, seconds)
    if api.car.is_open(part) then
        api.car.close(part, seconds)
        return false
    end
    return api.car.open(part, degrees, seconds)
end


-- Tasks: functions that may wait -----------------------------------------------------------

local console = { name = "console", frame = {}, keys = {}, hooks = {}, files = {} }
local scripts = {} -- all that are loaded
local commands = {} -- of the console, by name
local tasks = {}
local current -- the task that is running now
local list_changed = false -- the plugin's window has to hear about scripts, errors or commands
local driven -- the number of the car that the player drives now; nil in the menus
-- Whom scripts of add-ons run for: a car, by its number, or an add-on without a car, by its name. In here is what those have changed in the game.
local cars = {}
local NOTHING = pack()

-- Whether the scripts of this car run now. Those of an add-on without a car always do.
local function is_here(car)
    return type(car) ~= "number" or car == driven
end

-- The script of a car that he doesn't drive now. It waits until he does.
local function is_away(script)
    return not is_here(script.car)
end

local function owner()
    return current and current.owner or console
end

-- The car a script runs for, by its number. nil: any.
local function car_of(script)
    return type(script.car) == "number" and script.car or nil
end

local function switch_light(name, how)
    local number = car_of(owner()) or driven
    local now = number and host.switch_light(number, name, how) or -1
    if now >= 0 then
        return now == 1
    end
    return nil
end

-- car.light("Arc"): switches a light in the cabin of your car on when it is off, and the other way round. car.light("Arc", true) switches it on,
-- car.light("Arc", false) off. Returns whether it is on afterwards, or nil when your car has none of this name. Add-on cars can have such lights.
function api.car.light(name, on)
    return switch_light(name, on == nil and 2 or on and 1 or 0)
end

-- car.is_lit("Arc"): whether it is on now, or nil when your car has none of this name.
function api.car.is_lit(name)
    return switch_light(name, -1)
end

local function report(script, message, where)
    message = tostring(message)
    host.print((script == console and "" or script.name .. ": ") .. message, ERROR)
    -- Then the functions that led there, when there are any besides the script itself.
    local place = message:match("^[^:]+:%d+:")
    local lines = 0
    for line in (where or ""):gmatch("%s*([^\n]+)") do
        local helps = line:find("^[^%[%(]+:%d+:") and not line:find("^prelude:") and not line:find("in main chunk", 1, true)
        if helps and (lines > 0 or line:match("^[^:]+:%d+:") ~= place) and lines < 5 then
            host.print("    called from " .. line, ERROR)
            lines = lines + 1
        end
    end
    if script ~= console then
        script.error = message
        list_changed = true
    end
end

local function step(task)
    local before = current
    current = task
    host.answer_to(task.remote)
    local results = pack(resume(task.thread, unpack(task.arguments, 1, task.arguments.n)))
    task.arguments = NOTHING
    if not results[1] then
        task.done = true
        report(task.owner, results[2], traceback(task.thread))
        if task.failed then
            task.failed(tostring(results[2]))
        end
    elseif status(task.thread) == "dead" then
        task.done = true
        if task.finished then
            task.finished(unpack(results, 2, results.n))
        end
    else
        task.wake = host.clock() + results[2]
    end
    if task.done and task.remote then
        host.answered(task.remote)
    end
    current = before
    host.answer_to(before and before.remote)
end

local function start(script, fn, options, ...)
    -- Coroutines only take Lua functions; natives given directly to on_key() are C functions.
    local task = { owner = script, thread = create(function(...) return fn(...) end), arguments = pack(...), wake = 0 }
    task.finished = options and options.finished -- hears what it returns
    task.failed = options and options.failed     -- hears what went wrong
    task.remote = options and options.remote
    tasks[#tasks + 1] = task
    step(task)
    return task
end

-- Lets the game go on and comes back after so many milliseconds; wait(0) is the next frame.
function api.wait(milliseconds)
    local now = current
    if not now or not now.thread or running() ~= now.thread then
        error("wait() only works in the script itself and in functions given to on_key(), command() or start()", 2)
    end
    yield((tonumber(milliseconds) or 0) / 1000)
    current = now
end

-- Runs a function beside the script; it may use wait().
function api.start(fn, ...)
    if type(fn) ~= "function" then
        error("start() needs a function", 2)
    end
    start(owner(), fn, nil, ...)
end

local function back_to(before, ...)
    current = before
    return ...
end

-- As Lua's own. When a function of another script has made the mistake, it is this one's turn again afterwards.
function api.pcall(...)
    local before = current
    return back_to(before, pcall(...))
end

function api.xpcall(...)
    local before = current
    return back_to(before, xpcall(...))
end

-- A function of a script as another one calls it: what it asks for is for its own script, and names of files mean that one's.
local function as_its_own(script, fn)
    if not script.lent[fn] then
        script.lent[fn] = function(...)
            local before = current
            current = setmetatable({ owner = script }, { __index = before })
            return back_to(before, fn(...))
        end
    end
    return script.lent[fn]
end

-- Calls a function that must not wait. Returns false after an error.
local function call(script, fn, ...)
    local arguments = pack(...)
    local before = current
    current = { owner = script }
    local where
    local ok, message = xpcall(function() return fn(unpack(arguments, 1, arguments.n)) end, function(problem)
        where = traceback("", 2)
        return problem
    end)
    current = before
    if not ok then
        report(script, message, where)
    end
    return ok
end


-- Things a script can ask for ----------------------------------------------------------------

-- on_frame(function(seconds) ... end): many times a second, for drawing and for watching things.
function api.on_frame(fn)
    if type(fn) ~= "function" then
        error("on_frame() needs a function", 2)
    end
    local frame = owner().frame
    frame[#frame + 1] = fn
end

local function key_code(key)
    return host.key_code(tostring(key)) or error('"' .. tostring(key) .. '" is not the name of a key', 3)
end

-- on_key("F5", function() ... end)
function api.on_key(key, fn)
    local code = key_code(key)
    if type(fn) ~= "function" then
        error("on_key() needs a function", 2)
    end
    local keys = owner().keys
    keys[code] = keys[code] or {}
    keys[code][#keys[code] + 1] = fn
end

-- key_down("W"): is the key held right now?
function api.key_down(key)
    return host.key_down(key_code(key))
end

-- What all scripts together keep from the game.
local function publish_grabbed()
    local all = {}
    for index = 0, #scripts do
        local script = scripts[index] or console
        for _, code in ipairs(not is_away(script) and script.grabbed or {}) do
            all[#all + 1] = code
        end
    end
    host.grab_keys(all)
end

-- grab_keys({ "UP", "DOWN" }): the game doesn't see these keys, for example while your menu is
-- open. on_key() still does. grab_keys() gives them back.
function api.grab_keys(keys)
    local codes = {}
    for i, key in ipairs(keys or {}) do
        codes[i] = key_code(key)
    end
    owner().grabbed = codes
    publish_grabbed()
end

-- A short message on the screen.
function api.notify(text, seconds)
    host.notify(tostring(text), tonumber(seconds) or 4)
end

local ALIGN = { left = 0, centre = 0.5, center = 0.5, right = 1 }

-- draw_text(0.5, 0.1, "Hello", { size = 1.5, colour = "FFCC00", align = "centre" }): for one
-- frame, so call it in on_frame(). 0, 0 is the top left corner of the screen and 1, 1 the bottom
-- right one. opacity goes from 0 to 1.
function api.draw_text(x, y, text, options)
    options = options or {}
    host.draw_text(tonumber(x) or 0, tonumber(y) or 0, tostring(text), tonumber(options.size) or 1,
        tostring(options.colour or options.color or "FFFFFF"), tonumber(options.opacity) or 1, ALIGN[options.align] or 0)
end

-- draw_box(0.1, 0.1, 0.3, 0.05, { colour = "000000", opacity = 0.6 }): a filled box from its top
-- left corner, its width and its height, for one frame. What is drawn later is on top.
function api.draw_box(x, y, width, height, options)
    options = options or {}
    host.draw_box(tonumber(x) or 0, tonumber(y) or 0, tonumber(width) or 0, tonumber(height) or 0,
        tostring(options.colour or options.color or "000000"), tonumber(options.opacity) or 1)
end

-- Puts a function in the place of holder[key]. It gets the original as its first argument.
local function replace(script, name, holder, key, fn)
    local original, failed = holder[key], false
    local function replacement(...)
        if failed or host.online() then
            return original(...)
        end
        local before = current
        current = { owner = script }
        local results = pack(pcall(fn, original, ...))
        current = before
        if results[1] then
            return unpack(results, 2, results.n)
        end
        failed = true -- once is enough: the game goes on as if there was no hook
        report(script, "hook on " .. name .. " switched off: " .. tostring(results[2]))
        return original(...)
    end
    holder[key] = replacement
    return { holder = holder, key = key, original = original, replacement = replacement }
end

-- hook("GlobalUpdate", function(original, ...) ... return original(...) end) runs your function
-- whenever the game's scripts call one of theirs, or one of the natives ("Amax.LoadCar").
function api.hook(name, fn)
    local library, member = tostring(name):match("^([%w_]+)%.([%w_]+)$")
    local holder, key = game, name
    if library then
        holder, key = game[library], member
    end
    if type(holder) ~= "table" or type(holder[key]) ~= "function" then
        error(tostring(name) .. " is not a function of the game", 2)
    elseif type(fn) ~= "function" then
        error("hook() needs a function", 2)
    end
    local script = owner()
    script.hooks[#script.hooks + 1] = replace(script, name, holder, key, fn)
end


-- Files ----------------------------------------------------------------------------------------
-- What scripts, add-ons and other plugins share is in one tree of folders. It is only there in memory; the plugin BlurAddOns makes it. What kind of
-- file it is comes first, then the add-on:  "lua/roadster/roof.lua",  "animations/roadster/roof.cycle".  Without an add-on it is the player's own:
-- "lua/roof.lua".  And below "addons" each add-on is as it is:  "addons/roadster/roadster.bin".
-- A script needs less. "roof.cycle" is the one that lies beside it, or that of its own add-on, or else the player's own; "roadster/roof.cycle" is the
-- one of roadster.

local ENDINGS = { animations = ".cycle", audio = ".wav", lua = ".lua" }

-- As scripts write it: a \ would have to be there twice.
local function written(place)
    return (place:gsub("\\", "/"))
end

local function with_ending(name, kind)
    local ending = ENDINGS[kind]
    return name:sub(-#ending):lower() == ending and name or name .. ending
end

local function party(car)
    if not cars[car] then
        local add_on = car
        if type(car) == "number" then
            add_on = host.add_on_of_car(car)
        end
        cars[car] = { number = car, add_on = add_on, wishes = {} }
    end
    return cars[car]
end

-- The add-ons whose files a script means first: that of the car it runs for, and then the one that the script itself is from.
local function add_ons_of(script)
    local first = script.car and party(script.car).add_on or nil
    return first, script.home ~= first and script.home or nil
end

-- Whether a file is in the folder of the script, or in one in there.
local function is_beside(place, script)
    local folder = script.place and script.place:match("^.*\\"):lower()
    return folder ~= nil and place:lower():sub(1, #folder) == folder
end

-- Where the file is that a script means by this name, and whose it is; "" is the player. Nothing when there is none. What lies beside the script comes
-- first, then what the car has that it runs for, then its own add-on, and then the player's files.
local function find_file(script, kind, name)
    local first, second = add_ons_of(script)
    local place, whose = host.find_file(script.place or first, kind, name)
    if first and second and not (place and is_beside(place, script)) then
        local other, its = host.find_file(first, kind, name)
        if its == first then
            return other, its
        end
    end
    return place, whose
end

-- BlurTriggers looks for a clip or a sound itself, first in the car that the player drives and then in the player's own folder. So it only has to hear
-- the whole place when the script means another one.
function named_file(kind, name)
    if type(name) ~= "string" or name == "" then
        return name
    end
    name = with_ending(name, kind)
    local script = owner()
    local here = driven and party(driven).add_on or nil
    local key = tostring(here) .. "/" .. kind .. "/" .. name
    if not script.files[key] then
        local place, whose = find_file(script, kind, name)
        local is_of_script = place and (whose ~= "" or is_beside(place, script))
        script.files[key] = is_of_script and place ~= host.find_file(here, kind, name) and written(place) or name
    end
    return script.files[key]
end

local function files_for(asking)
    return {
        -- files.list("animations/roadster"): the places of all files in there, and in the folders in it. files.list("roadster") is everything in this
        -- add-on, and files.list() all there is. It takes a moment: not for on_frame().
        list = function(folder)
            local places = host.list_files(tostring(folder or ""))
            for i, place in ipairs(places) do
                places[i] = written(place)
            end
            return places
        end,

        -- files.find("roadster/notes.txt"): the place of this file, or nil. files.find("roof.cycle", "animations"): the one that car.animate("roof.cycle")
        -- plays.
        find = function(name, kind)
            local place = find_file(asking(), tostring(kind or ""), tostring(name))
            return place and written(place)
        end,

        -- files.exists("roadster/roof.lua"): true or false.
        exists = function(name, kind)
            return find_file(asking(), tostring(kind or ""), tostring(name)) ~= nil
        end,

        -- files.read("roadster/notes.txt"): what is in there, or nil when there is no such file.
        read = function(name, kind)
            local place = find_file(asking(), tostring(kind or ""), tostring(name))
            return place and host.read_file(place)
        end,
    }
end

api.files = files_for(owner)


-- Web pages, with the plugin BlurCef ----------------------------------------------------------
-- A page is a file in HTML with all that belongs to it. It is shown in a window over the game's picture, or on a screen in a
-- car. It has an object of the same name: BlurCef.on("name", value => ...) hears what a script sends, BlurCef.send("name", value)
-- answers.

local JSON_LETTERS = { ['"'] = '\\"', ["\\"] = "\\\\", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
local LUA_LETTERS = { ['"'] = '"', ["\\"] = "\\", ["/"] = "/", b = "\b", f = "\f", n = "\n", r = "\r", t = "\t" }

local function json_text(value)
    return '"' .. value:gsub('[%c"\\]', function(letter) return JSON_LETTERS[letter] or format("\\u%04x", letter:byte()) end) .. '"'
end

-- The game's Lua has short numbers: 0.1 would be 0.10000000149012. So few digits as it takes to get the same number again.
local function number_text(value)
    for digits = 7, 9, 2 do
        local text = format("%." .. digits .. "g", value)
        if tonumber(text) == value then
            return text
        end
    end
    return format("%.14g", value)
end

-- A value as pages understand it. above: the tables it is in.
local function to_json(value, above)
    local kind = type(value)
    if kind == "string" then
        return json_text(value)
    elseif kind == "number" then
        return value > -huge and value < huge and number_text(value) or "null" -- a page doesn't know the others
    elseif kind == "boolean" or kind == "nil" then
        return kind == "nil" and "null" or tostring(value)
    elseif kind ~= "table" then
        error("a page can't get a " .. kind, 0)
    elseif above[value] then
        error("a page can't get a table that is inside itself", 0)
    end
    above[value] = true
    local parts, count, length = {}, 0, #value
    for _ in pairs(value) do
        count = count + 1
    end
    local is_list = count == length -- an empty one, too
    if is_list then
        for i = 1, length do
            parts[i] = to_json(value[i], above)
        end
    else
        for key, entry in pairs(value) do
            if type(key) ~= "string" and type(key) ~= "number" then
                error("a page can't get a table with a " .. type(key) .. " as a key", 0)
            end
            parts[#parts + 1] = json_text(tostring(key)) .. ":" .. to_json(entry, above)
        end
    end
    above[value] = nil
    return (is_list and "[" or "{") .. concat(parts, ",") .. (is_list and "]" or "}")
end

-- What a page has said. A program has written it, so it is well-formed.
local function from_json(json)
    local at, read = 1

    local function letter_now() -- the next one that isn't a blank
        at = json:find("%S", at) or #json + 1
        return json:sub(at, at)
    end

    local function read_text()
        local parts, from = {}, at + 1
        while true do
            local stop = json:find('["\\]', from)
            parts[#parts + 1] = json:sub(from, stop - 1)
            if json:sub(stop, stop) == '"' then
                at = stop + 1
                return concat(parts)
            end
            local letter = json:sub(stop + 1, stop + 1)
            local code = letter == "u" and tonumber(json:sub(stop + 2, stop + 5), 16)
            parts[#parts + 1] = code and (code < 128 and char(code) or "?") or LUA_LETTERS[letter] -- all others stand there as they are
            from = stop + (code and 6 or 2)
        end
    end

    local function read_table(is_list)
        local result, key = {}, 0
        at = at + 1
        if letter_now():find("[%]}]") then
            at = at + 1
            return result
        end
        repeat
            if is_list then
                key = key + 1
            else
                letter_now()
                key = read_text()
                letter_now()
                at = at + 1 -- the colon
            end
            result[key] = read()
            letter_now()
            at = at + 1
        until json:sub(at - 1, at - 1) ~= ","
        return result
    end

    function read()
        local first = letter_now()
        if first == '"' then
            return read_text()
        elseif first == "{" or first == "[" then
            return read_table(first == "[")
        end
        local word = json:match("^[%w%.%+%-]+", at)
        at = at + #word
        if word == "true" or word == "false" then
            return word == "true"
        end
        return tonumber(word) -- nil for null
    end

    return read()
end


-- electrics.values: one table for all languages ------------------------------------------------

-- The tables in there that scripts have, by the name of the value, and how the others know them: told = the content, json = the same as BlurAddOns
-- writes it. A script can change something deep inside, so in every frame a table is compared with that. Those that no script has any more, go.
local electric_tables = setmetatable({}, { __mode = "v" })
local electric_notes = {}
local electric_held = {} -- keeps those of this frame until then

local function electric_json(name, value)
    local ok, json = pcall(to_json, value, {})
    if not ok then
        json = tostring(json):gsub("^a page can't get", format('electrics.values: "%s" can\'t be', name))
        error(json .. (type(value) == "function" and ". Other scripts get functions with use()" or ""), 0)
    end
    return json
end

local function keep_electric(name, value, json)
    electric_tables[name], electric_held[name] = value, value
    electric_notes[name] = value and { told = to_json(value, {}), json = json }
    return value
end

local function read_electric(name)
    local value, is_json = host.electric(name)
    if not is_json then
        return value
    end
    local mine, note = electric_tables[name], electric_notes[name]
    if mine and note.json == value then
        electric_held[name] = mine
        return mine
    end
    local new = from_json(value)
    if type(new) ~= "table" then
        return new
    elseif mine and to_json(mine, {}) == note.told then -- somebody else has changed it: whoever has the table sees that
        for key in pairs(mine) do
            mine[key] = nil
        end
        for key, entry in pairs(new) do
            mine[key] = entry
        end
        new = mine
    end
    return keep_electric(name, new, value)
end

local function write_electric(name, value)
    local answer = host.set_electric(name, electric_json(name, value))
    if answer == 0 then
        error(format("electrics.values.%s: only the game writes this one", name), 3)
    elseif answer < 0 then
        error(format('electrics.values: there is no room for "%s"', name), 3)
    end
    keep_electric(name, type(value) == "table" and value or nil, (host.electric(name)))
end

-- Once per frame, after all scripts: what they have changed inside of tables.
local function share_electrics()
    for name, note in pairs(electric_notes) do
        local mine = electric_tables[name]
        local ok, json = pcall(electric_json, name, mine)
        if not mine then
            electric_notes[name] = nil
        elseif not ok then
            host.print(json, ERROR)
            electric_notes[name], electric_tables[name] = nil, nil
        elseif json ~= note.told then
            host.set_electric(name, json)
            note.told, note.json = json, (host.electric(name))
        end
    end
    electric_held = {}
end

api.electrics = {
    -- electrics.values.speed: a value of the car you drive, for scripts, pages, plugins and settings. The game's own numbers are in there, what the
    -- car can switch, and all that somebody has written: electrics.values.boost = 0.8. A new name makes a new value. It can be a number, a text, true
    -- or false, or a table, also with other tables in it; nil takes it out. The last one who writes is right. In another car they begin anew.
    values = setmetatable({}, {
        __index = function(_, name)
            return read_electric(tostring(name))
        end,
        __newindex = function(_, name, value)
            write_electric(tostring(name), value)
        end,
    }),

    -- electrics.all(): a table with a copy of everything that is in there now, to go through with pairs().
    all = function()
        return from_json(host.electrics())
    end,
}

-- electrics.toggle("underglow"): makes a value true when it is false, 0 or nothing, and the other way round. Returns what it is afterwards.
function api.electrics.toggle(name)
    local value = read_electric(tostring(name))
    local is_on = not value or value == 0
    write_electric(tostring(name), is_on)
    return is_on
end

local windows = {}                                   -- all that are open, by their number
local screens = {}                                   -- those of cars that scripts listen to
local about = setmetatable({}, { __mode = "k" })     -- what this file knows about the windows and screens that scripts have

local function known(page)
    return about[page] or error("write it with a colon, like this: window:show()", 3)
end

-- The number of a page now, or nil when there is none: the player may be in another car.
local function number_of(page)
    return page.number or (page.screen and host.page_on_screen(page.screen, page.car)) or nil
end

local Screen = {}
Screen.__index = Screen

-- screen:send("trip", 12.5): the page hears it in BlurCef.on("trip", ...). It can be a number, a text, true or false, nil, or a table of
-- such. The page keeps the newest under each name, so it doesn't matter when it begins to listen. Returns false when there is no
-- such page now.
function Screen:send(name, value)
    local number = number_of(known(self))
    if not number then
        return false
    end
    local ok, json = pcall(to_json, value, {})
    if not ok then
        error(json, 2)
    end
    host.tell_page(number, tostring(name), json)
    return true
end

-- screen:on("mode", function(value) ... end): runs whenever the page says BlurCef.send("mode", value). It may use wait().
function Screen:on(name, fn)
    local page = known(self)
    if type(fn) ~= "function" then
        error("on() needs a name and a function", 2)
    end
    name = tostring(name)
    page.heard[name] = page.heard[name] or {}
    page.heard[name][#page.heard[name] + 1] = { script = owner(), run = fn }
    if page.screen and not page.listens then
        page.listens = true
        screens[#screens + 1] = page
    end
end

local Window = setmetatable({}, { __index = Screen }) -- a window can send() and on(), too
Window.__index = Window

-- window:show() shows it, on top of the others. window:show(false) does the same as window:hide(): then it goes on listening, but
-- draws nothing.
function Window:show(is_shown)
    local window = known(self)
    is_shown = is_shown == nil or is_shown and true or false
    window.wanted = is_shown
    if window.number and is_away(window.script) then
        window.put_away = is_shown
        return true
    end
    return window.number ~= nil and host.show_page(window.number, is_shown)
end

function Window:hide()
    return self:show(false)
end

function Window:is_shown()
    local window = known(self)
    return window.number ~= nil and host.is_page_shown(window.number)
end

-- Returns whether it is shown now.
function Window:toggle()
    local is_shown = not self:is_shown()
    self:show(is_shown)
    return is_shown
end

-- window:on_show(function(is_shown) ... end): runs whenever it appears or goes, whoever did that: this script, the page itself
-- (BlurCef.hide()), or the player with Escape.
function Window:on_show(fn)
    self:on(" shown", fn)
end

-- window:wants{ mouse = true, keys = false }: changes what cef.open() has said about that.
function Window:wants(options)
    local window = known(self)
    window.mouse, window.keys = options.mouse and true or false, options.keys and true or false
    return window.number ~= nil and host.set_page_wishes(window.number, window.mouse, window.keys)
end

-- Closes it for good.
function Window:close()
    local window = known(self)
    if window.number then
        windows[window.number] = nil
        host.close_page(window.number)
        window.number = nil
    end
end

api.cef = {}

-- For whom BlurCef opens a page of a script, and how the page is called for that. One that lies beside a script of the player's has the folder in front,
-- and when only the add-on has it that the script itself is from, its name comes first.
local function page_of(script, file)
    local first, second = add_ons_of(script)
    local plain = file:match("^[^%?#]*")
    if script.place and not script.car then
        local place = host.find_file(script.place, "lua", plain)
        if place and is_beside(place, script) then
            return 0, written(place:sub(#"lua\\" + 1)) .. file:sub(#plain + 1)
        end
    end
    if second and select(2, host.find_file(first, "BlurCef", plain)) ~= first then
        local place, whose = host.find_file(second, "BlurCef", plain)
        if whose == second and place:lower():find("^blurcef\\") then
            file = second .. "/" .. file
        end
    end
    return script.car or 0, file
end

-- cef.open("menu/menu.html", { mouse = true }) -> window: opens a page out of the folder of your scripts, over the whole picture; for a script in
-- the folder menu it is just "menu.html". Where the page is clear one sees the game. A picture always has 1080 "px" of the page from top to bottom. An add-on opens pages out of its folder
-- BlurCef, and "hud/clock.html" can be the page clock.html of the add-on hud. In the options:
--   mouse    the player gets a pointer for it as long as it is shown
--   keys     all keys are for the page as long as it is shown. Without this it gets them only while he writes into a text field
--   hidden   it waits for window:show()
--   x, y, width, height   only this part of the picture, in px
function api.cef.open(file, options)
    if type(file) ~= "string" or file == "" then
        error('cef.open() needs a page, for example "menu/menu.html"', 2)
    end
    options = options or {}
    local script = owner()
    local window = { heard = {}, wanted = not options.hidden, mouse = options.mouse and true or false, keys = options.keys and true or false }
    window.script = script
    window.put_away = window.wanted and is_away(script) -- it would be seen, but its car is somewhere else, or the scripts pause
    local whose, page = page_of(script, file)
    window.number = host.open_page(whose, page, tonumber(options.x) or 0, tonumber(options.y) or 0, tonumber(options.width) or 0,
        tonumber(options.height) or 0, window.wanted and not window.put_away, window.mouse, window.keys)
    windows[window.number] = window
    local handle = setmetatable({}, Window)
    about[handle] = window
    return handle
end

-- cef.screen("Dashboard") -> screen: the one of this name in the player's car, as the car's BlurCef.json calls it. Without a name it is
-- the only one, or any of them. It is there whatever car he drives later: then send() and on() are about that one. In the script of
-- an add-on car it is always a screen of that car.
function api.cef.screen(name)
    local handle = setmetatable({}, Screen)
    about[handle] = { heard = {}, screen = tostring(name or ""), car = car_of(owner()) or 0 }
    return handle
end

-- Takes away the windows of cars that he doesn't drive, in an online session all of them, and brings the others back.
local function sort_windows(is_online)
    for number, window in pairs(windows) do
        local has_to_go = is_online or is_away(window.script)
        if window.wanted and has_to_go ~= (window.put_away or false) then
            window.put_away = has_to_go
            host.show_page(number, not has_to_go)
        end
    end
end

local function close_windows()
    for number, window in pairs(windows) do
        window.number = nil
        host.close_page(number)
    end
    windows, screens = {}, {}
end


-- The songs of a race ---------------------------------------------------------------------------

-- The game's own songs, by what its files call them: the title and who made it.
local SONGS = {
    AtomicMoog = { "Atomic Moog (The Qemists Remix)", "Coldcut" },
    Bump = { "Bump (Best Fwends Remix)", "Spank Rock" },
    Coleen = { "Coleen (Rhythm Beater Remix)", "The Heavy" },
    Delucid = { "Delucid", "Pest" },
    DemNaLikeMe = { "Dem Na Like Me (VIP Mix)", "The Qemists" },
    EverythingIsUnderControl = { "Everything Is Under Control (DJ Kentaro Remix)", "Coldcut" },
    GadgetFunk = { "Gadget Funk", "The Herbaliser" },
    HarvestDance = { "Harvest Dance", "DJ Kentaro" },
    LetThereBeLight = { "Let There Be Light", "The Qemists" },
    MakeItSo = { "Make It So (XXXChange Remix)", "Daedelus" },
    Nothing2Step2 = { "Nothing2Step2 (Trevor Loveys Remix)", "Thunderheist" },
    OnTheRun = { "On The Run (VIP Mix)", "The Qemists" },
    PatPong = { "Pat Pong (Solid Groove Mix)", "Pest" },
    RedLaserBeam = { "Red Laser Beam", "Hexstatic" },
    Stompbox = { "Stompbox (Spor Remix)", "The Qemists" },
    SWAG = { "S.W.A.G.", "The Qemists" },
    TeQuiero = { "Te Quiero (ATFC Remix)", "Zero dB" },
    ThatGirl = { "That Girl (feat. Sway)", "Two Fingers" },
}

-- What shops and video sites add to a title in brackets. A remix stays one.
local EXTRAS = { "official", "audio", "video", "lyric", "visuali[sz]er" }

-- "Neon Harbour - Slow Comet (Official Audio)" is "Slow Comet", by Neon Harbour.
local function tidied(title)
    title = title:gsub("%s*[%(%[]([^%(%)%[%]]*)[%)%]]", function(inside)
        for _, extra in ipairs(EXTRAS) do
            if inside:lower():find(extra) then
                return ""
            end
        end
    end)
    title = title:gsub("^%s+", ""):gsub("%s+$", "")
    for _, dash in ipairs({ "%-", "\226\128\147" }) do
        local by, name = title:match("^(.-)%s+" .. dash .. "%s+(.+)$")
        if by and by ~= "" then
            return name, by
        end
    end
    return title, ""
end

local known_song = {} -- what is known about the song that was asked for last

local function about_song(wave)
    if known_song.wave == wave then
        return known_song
    end
    local own, score = SONGS[wave], wave:match("^BLUR_track(%d+)$")
    local title, artist
    if own then
        title, artist = own[1], own[2]
    elseif score then
        title, artist = "Score " .. score, "Blur"
    else
        title, artist = tidied((wave:gsub("_", " "):gsub("(%l)(%u)", "%1 %2")))
    end
    known_song = { wave = wave, title = title, artist = artist }
    return known_song
end

api.music = {
    -- music.track() -> table: the song of the race that plays now, or the one that is about to start after music.skip(). nil in the menus, while a race
    -- loads, and for a moment between two songs. In it: track (from 1), count (how many there are), title, artist and wave, its name in
    -- the game's files.
    track = function()
        local track, count, wave = host.music_song()
        if not track then
            return nil
        end
        local song = about_song(wave)
        return { track = track, count = count, title = song.title, artist = song.artist, wave = wave }
    end,

    -- music.skip(1): the next song, as when one ends. music.skip(-1): the one before. One can skip several in a row: only the last one starts. Returns
    -- false when no song of a race plays.
    skip = function(direction)
        return host.music_skip((tonumber(direction) or 1) < 0 and -1 or 1)
    end,
}


-- Scripts ------------------------------------------------------------------------------------
-- What the player has written himself may do everything. A script of an add-on comes from somebody else and gets less, see "Scripts of add-ons".

local loaded = {} -- the scripts, by whom they run for and where they are
local mounted = {} -- every script there is, also those that nobody has loaded: { name, place, note }
local safe_globals

local function unhook(script)
    for i = #script.hooks, 1, -1 do
        local hook = script.hooks[i]
        if hook.holder[hook.key] == hook.replacement then
            hook.holder[hook.key] = hook.original
        end
    end
    script.hooks = {}
end

-- What people call an add-on, or the one that brings a car.
local function shown_name(car)
    local add_on = car
    if type(car) == "number" then
        add_on = party(car).add_on or "a car of the game"
    end
    local number = tonumber(add_on:match("^#(%-?%d+)$")) -- that is how it is called without the tree
    for _, one in ipairs(number and api.addon_cars() or {}) do
        if (one.id - number) % 2 ^ 32 == 0 then
            return (one.pack:gsub("%.pak$", ""))
        end
    end
    return add_on
end

-- "roadster/roof.lua", whatever folder of the add-on it is in. The player's own ones have nothing in front: "roof.lua".
local function name_of(place)
    local add_on, file = place:match("^(#%-?%d+)\\(.+)$")
    if add_on then
        return shown_name(add_on) .. "/" .. written((file:gsub("^lua\\", "")))
    end
    return written((place:gsub("^[^\\]+\\", "")))
end

-- All scripts there are, and how they are.
local function overview()
    local list, is_loaded = {}, {}
    for i, script in ipairs(scripts) do
        list[i] = { name = script.name, error = script.error, note = is_away(script) and "waits until you drive the car" or nil }
        is_loaded[script.place:lower()] = true
    end
    for _, script in ipairs(mounted) do
        if not is_loaded[script.place:lower()] then
            list[#list + 1] = { name = script.name, note = script.note }
        end
    end
    return list
end

-- Tells the plugin's window which scripts there are, what went wrong, and which commands.
local function publish()
    list_changed = false
    host.scripts_changed(overview(), ordered_keys(commands))
end

-- Loads the script at this place, unless it runs already. whose: the add-on that it is from; "": the player has written it. car: whom it runs for, and
-- then it has the rights of an add-on; nil: the player.
local function load_script(place, whose, car)
    local key = tostring(car or "") .. " " .. place:lower()
    if loaded[key] then
        return loaded[key]
    end
    local name = name_of(place)
    local script = {
        name = name, car = car, home = whose ~= "" and whose or nil, place = place, frame = {}, keys = {}, hooks = {},
        files = {},                                 -- what named_file() has found
        lent = setmetatable({}, { __mode = "k" }),  -- its functions as others get them
    }
    if car and party(car).add_on ~= script.home then
        script.name = name .. " for " .. shown_name(car)
    end
    script.globals = car and safe_globals(script) or setmetatable({}, { __index = api })
    script.globals.script_name = script.home and name:match("/(.+)$") or name
    loaded[key] = script
    scripts[#scripts + 1] = script
    list_changed = true
    local chunk, message = host.load_script(place, name)
    if chunk then
        setfenv(chunk, script.globals)
        start(script, chunk)
    else
        report(script, message)
    end
    return script
end

-- The car that an add-on brings: the one the player drives, or else its first. nil when it brings none.
local function car_from(add_on)
    if driven and party(driven).add_on == add_on then
        return driven
    end
    return host.cars_of(add_on)[1]
end

-- The script that another one means by this name; it is loaded when nobody has done that yet. nil: there is none. What an add-on asks for runs for the
-- same car, with the same rights. The player's own scripts get the one that runs for the car that brings it.
local function script_called(asking, name)
    local place, whose = find_file(asking, "lua", name)
    if not place then
        return nil
    end
    return load_script(place, whose, asking.car or whose ~= "" and (car_from(whose) or whose) or nil)
end

-- Why there is no script of this name: where it was looked for, and where one is that is called like it.
local function missing(asking, name)
    local folder = host.script_folder()
    local add_on, file = name:match("^([^/\\]+)[/\\](.+)$")
    local text
    if add_on and #host.list_files("addons/" .. add_on) > 0 then
        text = format("the add-on %s has no script %s", add_on, written(file))
    elseif add_on then
        text = format("there is no script %s: no add-on is called %s, and %s has no such file", written(name), add_on, folder)
    else
        local places = {}
        for i = 1, 2 do
            local own = select(i, add_ons_of(asking))
            if own then
                places[#places + 1] = "in the add-on " .. shown_name(own)
            end
        end
        places[#places + 1] = "in " .. folder
        text = format("there is no script %s %s", name, concat(places, ", and none "))
    end
    local wanted, others = "/" .. written(name):match("[^/]*$"):lower(), {}
    for _, place in ipairs(host.list_files("lua")) do
        local other = name_of(place)
        if #others < 3 and ("/" .. other:lower()):sub(-#wanted) == wanted then
            others[#others + 1] = '"' .. other .. '"'
        end
    end
    if #others > 0 then
        text = text .. ". There is " .. concat(others, " and ")
    end
    if not host.has_tree() then
        text = text .. ". For scripts of other add-ons you need the plugin BlurAddOns, 0.17 or newer"
    end
    return text
end

-- What use() gives: the functions and variables of a script, to look at and to call.
local function things_of(script)
    return setmetatable({}, {
        __index = function(_, key)
            local value = rawget(script.globals, key)
            if value == nil then
                error(format("there is no %s in %s%s", tostring(key), script.name, script.error and ", which has a mistake: " .. script.error or ""), 2)
            end
            return type(value) == "function" and as_its_own(script, value) or value
        end,
        __newindex = function(_, key)
            error(format("%s can only be changed in %s", tostring(key), script.name), 2)
        end,
    })
end

local function use_for(asking, name)
    if type(name) ~= "string" or name == "" then
        error('use() needs the name of a script, for example "doors.lua" or "roadster/roof.lua"', 3)
    end
    name = with_ending(name, "lua")
    return things_of(script_called(asking, name) or error(missing(asking, name), 3))
end

-- local doors = use("doors.lua"): what another script has made, so that  doors.open_all()  runs its function. The other one is loaded
-- first when it has to be, also when it is switched off by a _ in front of its name. use("roadster/roof.lua") is a script of the add-on roadster.
function api.use(name)
    return use_for(owner(), name)
end

local function load_scripts()
    for _, place in ipairs(host.starting_scripts()) do
        load_script(place, "", nil)
    end
    local cars_of = {}
    mounted = {}
    for _, place in ipairs(host.list_files("lua")) do
        local _, whose = host.find_file(nil, "", place)
        if whose and place:lower():find("%.lua$") then
            local name = name_of(place)
            local starts = whose ~= "" and not name:find("/.*/") -- right in the folder "lua" of an add-on
            cars_of[whose] = cars_of[whose] or host.cars_of(whose)
            if starts and #cars_of[whose] == 0 then
                load_script(place, whose, whose)
            end
            mounted[#mounted + 1] = { name = name, place = place, note = starts and "starts when you drive the car" or "starts when something asks for it" }
        end
    end
    host.listen_to_pages()
    publish()
end


-- Scripts of add-ons ------------------------------------------------------------------------------
-- An add-on can bring scripts, in its folder "lua". Those of a car run while the player drives it; in another one they wait, and what they have
-- changed in the game goes back. Those of an add-on without a car always run. What is in a folder further down only runs when another script, a trigger
-- or a page asks for it. They come from somebody else, so they get less than his own: they look at the race and change how it is driven. Menus,
-- profile and network are out of their reach, and so is all that runs a file from outside.

-- What they may ask the game: natives with names like these.
local NATIVES_OF_CARS = {
    Amax = { "^Get", "^Is", "^Has", "^SP_", "^PlayerHas", "^RepairVehicle$" },
    GameData = { "^Get", "^Has" },
    Multiplayer = { "^Get", "^Is" },
    Profile = { "^GetPrimaryPad$" },
    SinglePlayer = { "^%u%l+Info$" },
    UIScreen = { "^GetCurrentScreen$", "^IsPopupActive$" },
    UISystem = { "^PlaySound$" },
}
local NOT_FOR_CARS = { ["Amax.GetSetDebugDevMode"] = true } -- does more than its name says
-- The groups of tuning variables and developer commands they may use.
local TUNING_OF_CARS = {
    audio = true, camera2 = true, graphics = true, gravity = true, kanzen = true, perks = true, racingphysics = true, render = true,
    rumble = true, vehicle = true,
}

local function is_for_cars(library, name)
    for _, pattern in ipairs(NATIVES_OF_CARS[library] or {}) do
        if name:find(pattern) then
            return not NOT_FOR_CARS[library .. "." .. name]
        end
    end
    return false
end

-- A table of its own with the same in it. depth: how many levels of tables inside are copied as well.
local function copy(value, depth)
    if type(value) ~= "table" then
        return value
    end
    local result = {}
    for key, entry in pairs(value) do
        result[key] = depth > 0 and copy(entry, depth - 1) or entry
    end
    return result
end

local function is_same(a, b)
    if type(a) ~= "table" or type(b) ~= "table" then
        return a == b
    end
    for i = 1, #a do
        if a[i] ~= b[i] then
            return false
        end
    end
    return #a == #b
end

-- wish: a variable that the scripts of a car want to have another value. From now on it has that.
local function fulfil(wish)
    if wish.before == nil then
        wish.before = host.tune_get(wish.name)
    end
    host.tune_set(wish.name, wish.value)
    wish.now = host.tune_get(wish.name)
end

-- The variable is as it was before, unless somebody else has changed it meanwhile.
local function take_back(wish)
    if wish.before ~= nil and is_same(host.tune_get(wish.name), wish.now) then
        host.tune_set(wish.name, wish.before)
    end
    wish.before = nil
end

-- tune for the scripts of an add-on: as for all others, but only for what has to do with driving, and only as long as he drives its car.
local function tune_of(car)
    local function checked(name)
        name = tostring(name):match("^%s*(.-)%s*$")
        if not TUNING_OF_CARS[name:match("^[^%.]*"):lower()] then
            error(name .. " isn't for the scripts of add-ons", 3)
        end
        return name, name:lower()
    end
    return setmetatable({
        find = host.tune_find,
        run = function(name) host.tune_run((checked(name))) end,
        -- One of them, or without a name all that these scripts have changed.
        reset = function(name)
            local only = name and select(2, checked(name))
            for key, wish in pairs(car.wishes) do
                if not only or key == only then
                    take_back(wish)
                    car.wishes[key] = nil
                end
            end
        end,
    }, {
        __index = function(_, name)
            local plain, key = checked(name)
            local wish = car.wishes[key]
            if wish and not is_here(car.number) then
                return wish.value
            end
            return host.tune_get(plain)
        end,
        __newindex = function(_, name, value)
            local plain, key = checked(name)
            local wish = car.wishes[key] or { name = plain }
            local before = wish.value
            wish.value = copy(value, 0)
            if is_here(car.number) then
                local is_good, message = pcall(fulfil, wish)
                if not is_good then
                    wish.value = before
                    error((tostring(message):gsub("^prelude:%d+: ", "")), 2)
                end
            else
                host.tune_get(plain) -- is there such a variable?
            end
            car.wishes[key] = wish
        end,
    })
end

-- What the scripts of this car have changed in the game goes back.
local function put_back(car)
    for _, wish in pairs(car.wishes) do
        pcall(take_back, wish)
    end
    if car.speed and host.game_speed() == car.speed.now then
        host.game_speed(car.speed.before)
    end
    car.speed = nil
end

-- ... and comes again.
local function bring_back(car)
    for key, wish in pairs(car.wishes) do
        local is_good, message = pcall(fulfil, wish)
        if not is_good then
            host.print(format("%s: %s", shown_name(car.number), tostring(message)), ERROR)
            car.wishes[key] = nil
        end
    end
end

-- Everything that a script of an add-on can use.
function safe_globals(script)
    local car = party(script.car)
    local safe = {
        tune = tune_of(car), car = copy(api.car, 0), cef = copy(api.cef, 0), music = copy(api.music, 0), electrics = copy(api.electrics, 0), UIEnums = copy(game.UIEnums, 1),
        files = files_for(function() return script end),
    }
    for _, name in ipairs({ "addon_cars", "draw_box", "draw_text", "grab_keys", "in_race", "key_down", "notify", "on_frame", "on_key", "pcall",
        "print", "show", "start", "wait", "xpcall" }) do
        safe[name] = api[name]
    end
    function safe.game_speed(factor)
        if factor ~= nil and is_here(car.number) then
            car.speed = car.speed or { before = host.game_speed() }
            car.speed.now = host.game_speed(tonumber(factor))
        end
        return host.game_speed()
    end
    function safe.use(name)
        return use_for(script, name)
    end
    for _, library in ipairs(libraries) do
        safe[library] = setmetatable({}, {
            __index = function(_, name)
                if not is_for_cars(library, tostring(name)) then
                    error(format("%s.%s isn't for the scripts of add-ons", library, tostring(name)), 2)
                end
                return api[library][name]
            end,
            __newindex = function(_, name)
                error(format("%s.%s can't be changed", library, tostring(name)), 2)
            end,
        })
    end
    for _, name in ipairs({ "assert", "error", "ipairs", "next", "pairs", "rawequal", "rawget", "rawset", "select", "setmetatable", "tonumber",
        "tostring", "type", "unpack" }) do
        safe[name] = game[name]
    end
    for _, name in ipairs({ "coroutine", "math", "string", "table" }) do
        safe[name] = copy(game[name] or {}, 0)
    end
    safe.string.dump = nil
    return safe
end

-- The player gets into this car, or out of any (nil): the scripts of the last one wait from now on, and those of this one begin or go on.
local function drive(number)
    if driven then
        put_back(party(driven))
    end
    driven = number
    if number then
        local car = party(number)
        bring_back(car)
        for _, place in ipairs(car.add_on and host.starting_scripts(car.add_on) or {}) do
            load_script(place, car.add_on, number)
        end
    end
    publish_grabbed()
    sort_windows(false)
    list_changed = true
end

-- The function that a page of this script means: "open", or "garage.open" when it stands in a table. Only what the script has made
-- itself counts. "doors.open" can also be the function open in another script, doors.lua, and "roadster/roof.open" the one in roadster/roof.lua.
local function function_of(script, name)
    local function look(place, path)
        for part in path:gmatch("[^%.]+") do
            place = type(place) == "table" and rawget(place, part) or nil
        end
        return type(place) == "function" and place or nil
    end
    local fn = look(script.globals, name)
    local file, rest = name:match("^([^%.]+)%.(.+)$")
    if fn or not file then
        return fn, script
    end
    local other = script_called(script, file .. ".lua")
    return other and look(other.globals, rest), other
end

-- BlurCef.call("name", ...) in a page. to: the number of the page. The answer comes when the function is through, it may wait().
local function call_for_page(script, to, json)
    local number, name, count, values = unpack(from_json(json))
    local function answer(is_good, value)
        local ok, text = pcall(to_json, { number, is_good, value }, {})
        if not ok then
            text = to_json({ number, false, name .. " returns something else: " .. text }, {})
        end
        host.tell_page(to, " answer", text)
    end
    local fn, of
    if script then
        fn, of = function_of(script, name)
    end
    if not fn then
        local problem = format("there is no function %s in %s", name, script and script.name or "a script that goes with the page")
        host.print("BlurCef: " .. problem, WARNING)
        return answer(false, problem)
    end
    local options = { finished = function(value) answer(true, value) end, failed = function(message) answer(false, message) end }
    start(of, fn, options, unpack(values, 1, count))
end

local function unload_scripts()
    drive(nil)
    for _, car in pairs(cars) do -- those without a number, which always are here
        put_back(car)
    end
    cars = {}
    for i = #scripts, 1, -1 do
        unhook(scripts[i])
    end
    unhook(console)
    close_windows()
    console.frame, console.keys, console.grabbed, console.files = {}, {}, nil, {}
    scripts, loaded = {}, {}
    publish_grabbed()
    for name, command in pairs(commands) do
        if not command.builtin then
            commands[name] = nil
        end
    end
    for i = #tasks, 1, -1 do
        if not tasks[i].remote then
            tasks[i].done = true
        end
    end
end

local function reload()
    local number = driven
    unload_scripts()
    load_scripts()
    if number then
        drive(number)
    end
    local broken = 0
    for _, script in ipairs(scripts) do
        broken = broken + (script.error and 1 or 0)
    end
    host.print(format("%d script%s loaded%s", #scripts, #scripts == 1 and "" or "s",
        broken > 0 and (", " .. broken .. " with errors") or ""), INFO)
end


-- Console commands -----------------------------------------------------------------------------

-- command("moon", function(words) ... end, "what it does"): then type  moon  in the console.
function api.command(name, fn, help)
    if type(name) ~= "string" or not name:match("^[%a_][%w_]*$") then
        error("the name of a command is one word", 2)
    elseif type(fn) ~= "function" then
        error("command() needs a function", 2)
    elseif commands[name] and commands[name].builtin then
        error('the console has its own command "' .. name .. '" already', 2)
    end
    commands[name] = { run = fn, help = tostring(help or ""), owner = owner() }
    list_changed = true
end

local function builtin(name, usage, help, run)
    commands[name] = { run = run, usage = usage, help = help, owner = console, builtin = true }
end

local function list(names, limit, describe_one)
    for i, name in ipairs(names) do
        if i > limit then
            host.print(format("... and %d more; add another word to narrow it down", #names - limit), INFO)
            break
        end
        host.print(describe_one(name), INFO)
    end
end

local WIDTH = 112 -- letters that fit into a line of the window, more or less

-- A line for a list, with as much of the description as there is room for.
local function with_brief(line, what)
    local room = WIDTH - #line - 5
    if what == "" or room < 20 then
        return "  " .. line
    end
    return "  " .. line .. "   " .. (#what > room and what:sub(1, room - 3) .. "..." or what)
end

-- A description in as many lines as it needs.
local function print_text(value)
    local line = " "
    for word in value:gmatch("%S+") do
        if #line + 1 + #word > WIDTH then
            host.print(line, INFO)
            line = " "
        end
        line = line .. " " .. word
    end
    host.print(line, INFO)
end

local function native_line(name)
    local arguments, returns, tags = host.native_info(name)
    return format("%s(%s)%s%s", name, arguments, returns ~= "" and (" -> " .. returns) or "",
        tags ~= "" and ("   [" .. tags .. "]") or "")
end

-- What a search has found: first the names with the words in them, then those that only mention the words.
local function print_found(what, words, names, named, describe_one)
    if words == "" then
        host.print(#names .. " " .. what, INFO)
    else
        host.print(format('%d %s with "%s"%s', named, what, words,
            #names > named and format(", and %d that mention it", #names - named) or ""), INFO)
    end
    list(names, 40, describe_one)
end

local function variable_line(name)
    local value, kind, _, _, changed, unused = host.tune_info(name)
    if kind == "command" then
        return name .. (unused and "   (does nothing any more)" or "   (command: run " .. name .. ")")
    end
    return format("%s = %s%s%s", name, value, changed and "   (changed)" or "", unused and "   [not used by the game any more]" or "")
end

local function variable_details(name)
    local value, kind, original, range, changed, unused, save, what, use = host.tune_info(name)
    host.print(name, INFO)
    if kind == "command" then
        host.print("  a developer command. Start it with:  run " .. name, INFO)
    else
        host.print(format("  now %s%s   (%s%s)", value, changed and (", the game's own value is " .. original) or "", kind,
            range ~= "" and (", " .. range) or ""), INFO)
    end
    if what ~= "" then
        print_text(what)
    end
    if use ~= "" and not unused then
        print_text("Use: " .. use)
    end
    if unused then
        host.print("  The shipped game doesn't use it any more, so it probably does nothing.", INFO)
    end
    if save then
        host.print("  Changes your save game.", WARNING)
    end
end

builtin("help", "help [name]", "this list, or everything about one native, variable or command", function(name)
    if name == "" then
        host.print("Type a native to call it, for example:  Amax.GetNumVehicles()", INFO)
        host.print("The console is Lua: 1 + 2, x = 5, for ... do ... end all work. And these commands:", INFO)
        for _, word in ipairs(ordered_keys(commands)) do
            host.print(format("  %-24s %s", commands[word].usage or word, commands[word].help), INFO)
        end
        return
    end
    local arguments, _, tags, what, use, examples = host.native_info(name)
    if arguments then
        host.print(native_line(name), INFO)
        print_text(what)
        if use ~= "" then
            print_text("Use: " .. use)
        end
        if tags:find("empty") then
            host.print("  It is empty in the PC version: calling it does nothing.", INFO)
        end
        if tags:find("race") then
            host.print("  Only works while a race is running.", INFO)
        end
        for i, example in ipairs(examples) do
            host.print((i == 1 and "  The game itself calls it like this:  " or "                                       ") .. example, INFO)
        end
    elseif host.tune_info(name) then
        variable_details(name)
    elseif commands[name] then
        host.print(format("%s   %s", commands[name].usage or name, commands[name].help), INFO)
    else
        local similar = host.suggest(name)
        host.print('nothing is called "' .. name .. '"' .. (similar and (". Did you mean " .. similar .. "?")
            or ". Try  natives " .. name .. "  or  find " .. name), WARNING)
    end
end)

builtin("natives", "natives [words]", "natives with these words in their name or description", function(words)
    local names, named = host.find_natives(words)
    print_found("natives", words, names, named, function(name)
        return with_brief(native_line(name), (select(4, host.native_info(name))))
    end)
end)

builtin("find", "find <words>", "tuning variables with these words in their name or description", function(words)
    local names, named = host.tune_find(words, true)
    print_found("tuning variables", words, names, named, function(name)
        return with_brief(variable_line(name), (select(8, host.tune_info(name))))
    end)
end)

builtin("get", "get <variable>", "the value of a tuning variable", function(name)
    if host.tune_info(name) then
        variable_details(name)
    else
        error('there is no tuning variable "' .. name .. '". Try:  find ' .. name, 0)
    end
end)

builtin("set", "set <variable> <value>", "changes a tuning variable", function(rest)
    local name, value = rest:match("^(%S+)%s+(.+)$")
    if not name then
        error("like this:  set Vehicle.Gravity -5", 0)
    end
    host.tune_set_text(name, value)
    host.print(variable_line(name), RESULT)
end)

builtin("reset", "reset [variable]", "gives one variable, or all of them, the game's own value again", function(name)
    if name == "" and host.game_speed() ~= 1 then
        host.game_speed(1)
    end
    host.print(format("%d reset", host.tune_reset(name ~= "" and name or nil)), RESULT)
end)

builtin("speed", "speed [factor]", "how fast the game runs: 1 is normal, 0.3 slow motion", function(factor)
    if factor ~= "" and not tonumber(factor) then
        error("like this:  speed 0.3", 0)
    end
    host.print(format("speed %.4g", host.game_speed(tonumber(factor))), RESULT)
end)

builtin("run", "run <command>", "runs one of the developers' commands", function(name)
    host.tune_run(name)
    if select(6, host.tune_info(name)) then
        host.print("done, but the shipped game takes no notice of this command", WARNING)
    else
        host.print("done", RESULT)
    end
end)

builtin("save", "save", "keeps all changed variables for the next start (tuning.json)", function()
    host.print(format("%d variables written to tuning.json", host.tune_save()), RESULT)
end)

builtin("enums", "enums [group]", "the numbers with names that natives use (UIEnums)", function(group)
    local enums = game.UIEnums or {}
    if group == "" then
        host.print(concat(ordered_keys(enums), "  "), INFO)
    elseif type(enums[group]) == "table" then
        host.print("UIEnums." .. group .. " = " .. describe(enums[group], 1, "", {}), INFO)
    else
        error("there is no group UIEnums." .. group, 0)
    end
end)

builtin("scripts", "scripts", "all scripts there are, also those of add-ons, and how they are", function()
    local list = overview()
    if #list == 0 then
        host.print("no scripts; put .lua files into " .. host.script_folder(), INFO)
    end
    for _, script in ipairs(list) do
        host.print(format("  %s   %s", script.name, script.error and "ERROR: " .. script.error or script.note or "ok"), INFO)
    end
end)

builtin("reload", "reload()", "loads all scripts again after you changed them", reload)
builtin("clear", "clear", "empties this window", host.clear)

console.globals = setmetatable({}, { __index = api })

local function refuse(remote, message, level)
    host.answer_to(remote)
    host.print(message, level)
    host.answer_to(nil)
    if remote then
        host.answered(remote)
    end
end

local function run_line(text, remote)
    host.print(text, INPUT)
    if host.online() then
        return refuse(remote, "Commands are off while an online session is running.", WARNING)
    end
    local word, rest = text:match("^%s*([%a_][%w_]*)%s*(.-)%s*$")
    local command = word and commands[word]
    if command and command.builtin then -- reload() and find("gravity") are the same as  reload  and  find gravity
        rest = rest:match('^%(%s*"([^"]*)"%s*%)$') or rest:match("^%(%s*'([^']*)'%s*%)$") or rest:match("^%(%s*%)$") and "" or rest
    end
    if command and not rest:find("^[%(%.%[=:,]") then -- "find gravity", but not "find = 3"
        local words = {}
        for part in rest:gmatch("%S+") do
            words[#words + 1] = part
        end
        start(command.owner, command.run, { remote = remote }, command.builtin and rest or words, rest)
        return
    end
    local is_value = true
    local chunk, message = loadstring("return " .. text, "=console")
    if not chunk then
        is_value = false
        chunk, message = loadstring(text, "=console")
    end
    if not chunk then
        return refuse(remote, message, ERROR)
    end
    setfenv(chunk, console.globals)
    start(console, chunk, { remote = remote, finished = function(...)
        for i = 1, select("#", ...) do
            host.print(describe((select(i, ...)), 3, "", {}), RESULT)
        end
        if is_value and select("#", ...) == 0 then
            host.print("done", RESULT)
        end
    end })
end


-- What the plugin calls ------------------------------------------------------------------------

local function run_frame(script, seconds)
    local i = 1
    while script.frame[i] do
        if call(script, script.frame[i], seconds) then
            i = i + 1
        else
            remove(script.frame, i) -- the same error every frame helps nobody
        end
    end
end

local next_look = 0

return {
    load = load_scripts,
    reload = reload,
    line = run_line,

    frame = function(seconds)
        local now = host.clock()
        if now >= next_look then
            next_look = now + 0.2
            local number = api.in_race() and host.driven_car() or nil
            if number ~= driven then
                drive(number)
            end
        end
        for i = 1, #tasks do -- tasks started meanwhile have had their first turn already
            local task = tasks[i]
            if not task.done and task.wake <= now and not is_away(task.owner) then
                step(task)
            end
        end
        for i = #tasks, 1, -1 do
            if tasks[i].done then
                remove(tasks, i)
            end
        end
        run_frame(console, seconds)
        for _, script in ipairs(scripts) do
            if not is_away(script) then
                run_frame(script, seconds)
            end
        end
        if next(electric_notes) then
            share_electrics()
        end
        if list_changed then
            publish()
        end
    end,

    key = function(code)
        for index = 0, #scripts do
            local script = scripts[index] or console
            for _, fn in ipairs(not is_away(script) and script.keys[code] or {}) do
                start(script, fn)
            end
        end
    end,

    -- Something in the car was clicked. In BlurTriggers.json, or in that of an add-on car, its trigger names a script and a
    -- function in there, which gets: the part it sits on ("Door Left") or nil; what was done ("left", "right", "middle",
    -- "wheel" or "key"); how far the wheel was turned, less than 0 towards the player, or 1; and the name of the trigger.
    -- The script can be one of the car's add-on, or one of the player's own, or "doors/hood.lua" of another add-on.
    trigger = function(number, file, name, part, event, amount, trigger)
        file = with_ending(file, "lua")
        local place, whose = host.find_file(party(number).add_on, "lua", file)
        local script = place and load_script(place, whose, whose ~= "" and number or nil)
        local fn = script and rawget(script.globals, name) -- only what the script has made itself
        if type(fn) == "function" then
            start(script, fn, nil, part ~= "" and part or nil, event, amount, trigger)
        elseif script then
            host.trigger_failed(format('"%s": there is no function %s in %s%s', trigger, name, script.name, script.error and ", which has a mistake: " .. script.error or ""))
        else
            host.trigger_failed(format('"%s": %s', trigger, missing({ car = number }, file)))
        end
    end,

    -- A page says something. Its name begins with a blank when it is the plugin BlurCef that says it. For a screen in a car: which
    -- car, what the screen is called, and which script of the add-on goes with it. Without a name the screen has just come to life.
    page = function(number, car, screen, file, name, json)
        file = file ~= "" and with_ending(file, "lua") or nil
        local script = file and script_called({ car = car }, file)
        if name == "" then
            if file and not script then
                host.print(format("BlurCef.json of %s: %s", shown_name(car), missing({ car = car }, file)), WARNING)
            end
            return
        elseif name == " call" then
            return call_for_page(windows[number] and windows[number].script or script, number, json)
        end
        local value = from_json(json)
        if name == " shown" and windows[number] and not windows[number].put_away then -- the player has closed it, or the page itself
            windows[number].wanted = value
        end
        local function tell(page)
            for _, listener in ipairs(page.heard[name] or {}) do
                start(listener.script, listener.run, nil, value)
            end
        end
        if screen == "" then
            if windows[number] then
                tell(windows[number])
            end
            return
        end
        for _, page in ipairs(screens) do
            if (page.car == 0 or page.car == car) and (page.screen == "" or page.screen:lower() == screen:lower()) then
                tell(page)
            end
        end
    end,

    -- An online session begins or ends: the scripts pause, so their windows go as well, and come back afterwards.
    online = function(is_online)
        if is_online then
            drive(nil)
        end
        for _, car in pairs(cars) do
            if type(car.number) ~= "number" then
                (is_online and put_back or bring_back)(car)
            end
        end
        sort_windows(is_online)
    end,
}
