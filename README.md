# BlurScriptHook

ASI plugin that adds a console, the game's own functions (natives) and your own Lua scripts to Blur (2010, PC).

![The console](docs/console.png)

Blur's menus and HUD are written in Lua, and the engine offers them 1,103 functions. The developers
also left 3,297 tuning variables and 103 commands of their own in the game, and it still reads most of
them. The plugin runs inside that same Lua, so the console and your scripts can use all of it.

**Look things up: [c6g3.github.io/BlurScriptHook](https://c6g3.github.io/BlurScriptHook/)** explains every function,
variable, command and enum: what it does, what it is good for and how to call it. It has a search and more than 30 scripts
to copy. Without internet, the same page is `[game folder]\scripts\BlurScriptHook\natives.html`.

[![The reference](docs/natives.png)](https://c6g3.github.io/BlurScriptHook/)

## Install

1. Get the newest `BlurScriptHook-….zip` from the [Releases](https://github.com/C6G3/BlurScriptHook/releases) page.
2. Close Blur and unpack the zip into `[game folder]`, the folder where `Blur.exe` is. If Windows asks whether to replace
   `dinput8.dll`, say yes.
3. Start Blur. A message in the top left corner says that the plugin runs.

These are there now:

| | |
| --- | --- |
| `[game folder]\dinput8.dll` | the ASI loader, which loads plugins into the game |
| `[game folder]\scripts\BlurScriptHook.asi` | the plugin |
| `[game folder]\scripts\BlurScriptHook` | the reference and the scripts |

The ASI loader comes with the zip because it is easy to get the wrong one: Blur is a 32-bit game, and with a 64-bit
`dinput8.dll` nothing happens at all.

For an update, unpack the new zip over the old one. To keep your settings and changes, skip `BlurScriptHook.ini` and the
scripts you have changed when Windows asks.

To take the plugin out again, delete `BlurScriptHook.asi`, `BlurScriptHook.ini` and the folder `BlurScriptHook` in
`[game folder]\scripts`.

**No message in the top left corner?** Look into `[game folder]\scripts\BlurScriptHook.log`, which the plugin writes anew
whenever the game starts. If there is none, or an old one, the plugin wasn't loaded: take `dinput8.dll` from the zip once
more, security software sometimes removes it. "This is not the Blur.exe the plugin was made for" means that the game isn't
version 1.2; the plugin stays switched off then.

It works beside the AMAX online mod. Take version 0.8.2 or newer for that: with older ones the game ended soon after the
start.

**New cars** are the job of another plugin, [BlurAddOns](https://github.com/C6G3/BlurAddOns). Both work side by side.
(Until 0.7 that was a part of this one.)

## In the game

| Key | |
| --- | --- |
| F8 | the console, the list of natives, the tuning variables and your scripts |
| F7 | the trainer, a small menu made with a script: the arrow keys choose and change, Enter does it |

Things to type into the console:

| | |
| --- | --- |
| `help` | all commands |
| `natives repair` | functions that have to do with "repair" |
| `help Amax.RepairVehicle` | what one function or variable does, and how it is used |
| `Amax.GetNumVehicles()` | calls a function and shows what it returns |
| `find gravity` | variables that have to do with "gravity" |
| `set Vehicle.Gravity -3` | changes one; `reset Vehicle.Gravity` takes it back |
| `save` | keeps your changes for the next start |
| `speed 0.3` | slow motion; `speed 1` is normal |

The Tab key completes names, the arrow up brings back earlier lines.

### Good ones to start with

| | |
| --- | --- |
| `Vehicle.Gravity` | -9.8 is normal, 0 is none |
| `Perks.Gift.Any.Type`, then `run Perks.Gift.Any.GrantPerk` | gives you a power-up; `FirePerk` fires it at once |
| `Perks.Gift.Any.Replenish` | power-ups are never used up |
| `run Perks.Nitrous.Debug.SavePosition`, `LoadPosition` | remembers where you are, and puts you back there |
| `Amax.SpectateVehicle(3)` | watches another car; you are car 0 in the single-player game |
| `Amax.StartPhotoCam()`, `Amax.EndPhotoCam()` | the photo camera, in the middle of a race |
| `Camera2.CameraChoice` | the developers' cameras, for example `FlyCamera`; `GameFeed` is normal |
| `Cheats.NumEventLaps` | laps of the next race |

All of these were tried in the game. The [reference](https://c6g3.github.io/BlurScriptHook/) marks them with "tried in the
game", and has many more.

## Your own scripts

![The trainer](docs/trainer.png)

Scripts are `.lua` files in `[game folder]\scripts\BlurScriptHook`. After a change, type
`reload` in the console; the game keeps running. Mistakes show up on the Scripts page and never
stop the game or other scripts.

```lua
-- Slow motion for two seconds when you press B.
on_key("B", function()
    game_speed(0.3)
    wait(2000)
    game_speed(1)
end)
```

`trainer.lua` is switched on when you install, and so is `living_cars.lua`: in new cars that have the parts for it the engine shakes on
its mounts and the driver pulls a paddle for every gear. The other examples have a `_` in front of their name,
which switches a script off: `_hello.lua` (start here), `_slow_motion.lua`, `_hud.lua`,
`_doors.lua` and `_watch_screens.lua`. The [reference](https://c6g3.github.io/BlurScriptHook/) has more to copy, from a rev
counter to a menu of your own.

**Click it in the car:** with the plugin [BlurTriggers](https://github.com/C6G3/BlurTriggers) you point at a door, at the bonnet
or at a knob and click, and that can run a function of your script. `_doors.lua` shows how.

**Windows made with HTML:** with the plugin [BlurCef](https://github.com/C6G3/BlurCEF) your script opens a web page over the game.
Its buttons call the functions of your script and get what they return.

Besides Lua itself and all natives, a script has these (examples for each are in the reference, under
[Script helpers](https://c6g3.github.io/BlurScriptHook/#helpers)):

| | |
| --- | --- |
| `wait(ms)` | lets the game go on for so many milliseconds; `wait(0)` is one frame |
| `on_key("F6", fn)`, `key_down("W")` | a key was pressed; a key is held |
| `grab_keys({"UP", "ENTER"})` | the game doesn't see these keys, for a menu of your own; `grab_keys()` gives them back |
| `in_race()` | true while a race is on the screen |
| `addon_cars()` | the cars that the plugin [BlurAddOns](https://github.com/C6G3/BlurAddOns) has brought in: `id` and `pack` of each; an empty list without it |
| `car.open("Door Left")`, `car.close("Door Left")` | opens and shuts doors, lids, windows and mirrors of your car, with [BlurTriggers](https://github.com/C6G3/BlurTriggers). `car.toggle`, `car.slide`, `car.loosen`, `car.position`, `car.is_open` and `car.sound` go with them |
| `car.animate("roof.cycle")` | plays a movement that a car from [BlurAddOns](https://github.com/C6G3/BlurAddOns) brings along: a roof that folds itself away, for example. `car.animation` says how far it is. BlurTriggers 0.4 or newer does it |
| `car.turn("Needle Speed", 90)`, `car.shift("Engine Block", 0, 0.002, 0)` | hold a part of your car where you want it: a needle, a fan, an engine that shakes. `car.now()` says what the car does at this moment, from its speed to how far the driver has turned the wheel. `car.label` changes the words in a bubble of BlurTriggers, and `car.loop("fan.wav", "SteeringWheel", 0.4)` lets a sound go on. All of them need its version 0.5 |
| `car.light("Reading Left")` | switches a light in the cabin of your car on or off, when the car has some of its own; `car.is_lit` says how it is. [BlurAddOns](https://github.com/C6G3/BlurAddOns) 0.16 or newer does it |
| `music.track()`, `music.skip(1)` | the song of the race that plays now, with its title, its artist and, if it has one, its cover; and the next one or the one before. How loud the music is: `tune["Audio.System.VolumeSettings.MusicVolume"]` |
| `cef.open("menu.html", options)` | a web page over the game, with [BlurCef](https://github.com/C6G3/BlurCEF). `window:show()`, `window:send()` and `window:on()` go with it, and `BlurCef.call()` in the page. `cef.screen("Dashboard")` is a display in the car |
| `use("doors.lua")` | what another of your scripts has made: `use("doors.lua").open_all()` |
| `game_speed(0.3)` | how fast the game runs; 1 is normal |
| `on_frame(fn)` | runs many times a second, gets the seconds since the last time |
| `start(fn)` | runs a function beside the script, so it can `wait()` |
| `notify(text, seconds)` | a short message on the screen |
| `draw_text(x, y, text, options)` | for one frame; `options` can have `size`, `colour`, `opacity`, `align` |
| `draw_box(x, y, width, height, options)` | the same with `colour` and `opacity`; the screen goes from 0 to 1 |
| `tune["Name"]`, `tune["Name"] = value` | reads and changes a tuning variable |
| `tune.run(name)`, `tune.reset(name)`, `tune.find(words)`, `tune.save()` | commands and variables, as in the console |
| `command("word", fn, help)` | adds a command to the console |
| `hook("Library.Name", fn)` | runs your function when the game calls one of its own; see `_watch_screens.lua` |
| `print(...)`, `show(table)` | writes to the console |
| `game`, `script_name` | everything in the game's Lua, and the name of your file |

Keys are called `F1` to `F24`, `A`, `7`, `SPACE`, `ENTER`, `LEFT`, `PAGEUP`, `NUMPAD5` and so on.

## Safety

- **Online:** in an online session the plugin pauses and gives every variable the game's own value.
- **Local network:** there it works as usual. Scripts run on your PC only, and nobody else needs the plugin.
- **Your save:** functions that can erase or change it are refused, unless you set `ProtectSave=0` in
  `[game folder]\scripts\BlurScriptHook.ini`. A copy of your save is still a good idea.
- **Crashes:** many functions only work in a race. Outside one the plugin catches the crash and shows a
  message instead. That can't save you from everything.
- **Files:** nothing of the game is changed. Only the running game in memory is.
- **Scripts of new cars:** a car for BlurAddOns can bring scripts, in its folder `lua`. They run by themselves while you drive that car.
  In every other one they wait, and what they have changed in the game goes back; `scripts` in the console says which ones wait. They
  come from somebody else, so they get less than yours: they can look at the race and change how it is driven. Menus, your profile,
  the network, files and your own scripts are out of their reach. A `_` in front of a file's name switches it off here, too.
- An unknown version of `Blur.exe` leaves the plugin switched off.

## What is tested

In the running game, on 24 December 2026, in a single-player race: the plugin starts, the natives answer
correctly, and these did what they should: giving and firing power-ups, endless power-ups, repair, going back
to a remembered place, slow motion, gravity, watching another car, the photo camera, three of the developers'
cameras and the number of laps. That was version 0.7; since then, the add-on cars have moved into a plugin of their own.
On 26 December 2026: with version 0.10, a click on the door of a car that runs a function of a script, which opens it; with version
0.11, a window of BlurCef whose buttons and sliders call the functions of a script, and the display of a car that shows what a script
tells it. On 28 December 2026: with version 0.15, buttons in the roof of a car that switch its reading lamps. On 29 December
2026: with version 0.16, buttons on a steering wheel that change the song and how loud it is, and a display that shows it, with the
game's own songs and with those of a music mod.

Two things had no effect and are marked so in the reference: extra cars in a career race
(`Game.Debug.NumAdditionalCars`) and `Vehicle.Components.Damage.ApplyDamage`. Everything else in the reference
follows from reading the game's code and may turn out differently. The examples there were run with the game's own Lua, but
outside the running game.

## Thanks

- [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) for Ultimate ASI Loader, the `dinput8.dll` in the zip,
  [ocornut](https://github.com/ocornut/imgui) for Dear ImGui and
  [TsudaKageyu](https://github.com/TsudaKageyu/minhook) for MinHook.
- The people who took Blur apart before: Aib0t (Bluriest, AMAX-EMU), tobii-dev (blur-lua-loader,
  blur-d3d9-hooks) and 7tg (blur-tr), who showed that `.asi` plugins work in Blur.

Blur belongs to Activision. This project contains no files of the game. To build the plugin yourself, see
[docs/BUILDING.md](docs/BUILDING.md).
