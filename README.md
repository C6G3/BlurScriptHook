# BlurScriptHook

ASI plugin that adds a console, the game's own functions (natives) and your own Lua scripts to Blur (2010, PC).

![The console](docs/console.png)

Blur's menus and HUD are written in Lua, and the engine offers them 1,103 functions. The developers
also left 3,297 tuning variables and 103 commands of their own in the game, and it still reads most of
them. The plugin runs inside that same Lua, so the console and your scripts can use all of it.

**Look things up: open [`natives/index.html`](natives/index.html)** in your browser (in the zip it is
`scripts\BlurScriptHook\natives.html`). It has every function, variable and command, with search.

![The reference](docs/natives.png)

## Install

1. Get the newest `BlurScriptHook-….zip` from the [Releases](https://github.com/C6G3/BlurScriptHook/releases) page.
2. Close Blur and unpack the zip into the game's folder, where `Blur.exe` is. There is a folder `scripts` then with
   `BlurScriptHook.asi` in it.
3. Is there a `dinput8.dll` next to `Blur.exe`? If not, Blur needs an ASI loader first: take the one out of
   `Ultimate-ASI-Loader.zip` from [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases)
   (not the `_x64` one, because Blur is a 32-bit game) and put it there.
4. Start Blur. A message in the top left corner says that the plugin runs.

For an update, unpack the new zip over the old one. To keep your settings and changes, skip `BlurScriptHook.ini` and the
scripts you have changed when Windows asks.

To take the plugin out again, delete `BlurScriptHook.asi`, `BlurScriptHook.ini` and the folder `BlurScriptHook` in
`scripts`.

It needs version 1.2 of Blur. Any other `Blur.exe` leaves it switched off, and `scripts\BlurScriptHook.log` says so.

**New cars** are the job of another plugin, [BlurAddOns](https://github.com/C6G3/Blur-Addons). Both work side by side.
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
| `natives vehicle` | functions with "vehicle" in their name |
| `help Amax.RepairVehicle` | everything about one function or variable |
| `Amax.GetNumVehicles()` | calls a function and shows what it returns |
| `find gravity` | variables with "gravity" in their name |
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

All of these were tried in the game. The reference marks them with "tried in the game".

## Your own scripts

![The trainer](docs/trainer.png)

Scripts are `.lua` files in `scripts\BlurScriptHook` in the game's folder. After a change, type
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

`trainer.lua` is switched on when you install. The other examples have a `_` in front of their name,
which switches a script off: `_hello.lua` (start here), `_slow_motion.lua`, `_hud.lua` and
`_watch_screens.lua`.

Besides Lua itself and all natives, a script has:

| | |
| --- | --- |
| `wait(ms)` | lets the game go on for so many milliseconds; `wait(0)` is one frame |
| `on_key("F6", fn)`, `key_down("W")` | a key was pressed; a key is held |
| `grab_keys({"UP", "ENTER"})` | the game doesn't see these keys, for a menu of your own; `grab_keys()` gives them back |
| `in_race()` | true while a race is on the screen |
| `addon_cars()` | the cars that the plugin [BlurAddOns](https://github.com/C6G3/Blur-Addons) has brought in: `id` and `pack` of each; an empty list without it |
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
- **Your save:** functions that can erase or change it are refused, unless you set `ProtectSave=0` in
  `scripts\BlurScriptHook.ini`. A copy of your save is still a good idea.
- **Crashes:** many functions only work in a race. Outside one the plugin catches the crash and shows a
  message instead. That can't save you from everything.
- **Files:** nothing of the game is changed. Only the running game in memory is.
- An unknown version of `Blur.exe` leaves the plugin switched off. Everything it did is in
  `scripts\BlurScriptHook.log`.

## What is tested

In the running game, on 24 December 2026, in a single-player race: the plugin starts, the natives answer
correctly, and these did what they should: giving and firing power-ups, endless power-ups, repair, going back
to a remembered place, slow motion, gravity, watching another car, the photo camera, three of the developers'
cameras and the number of laps. That was version 0.7; 0.8 is the same without the add-on cars.
`.\tools\blur.ps1 -File tests\race_test.lua` does most of it again with you at the wheel.

Two things had no effect and are marked so in the reference: extra cars in a career race
(`Game.Debug.NumAdditionalCars`) and `Vehicle.Components.Damage.ApplyDamage`. Everything else in the reference
follows from reading the game's code and may turn out differently.

`.\build.ps1 -Test` checks the plugin without the game: it loads your `Blur.exe` and the ASI loader into a
test program, starts the game's real Lua with its real functions and variables, and plays through the
console, the scripts and the menu. Close the game first.

The descriptions in the reference come from three places: the game's own error messages (366 functions),
how the game's scripts call a function (834), and the game's code. A few functions have hand-written notes.

## Build it yourself

In PowerShell, in this folder: `.\build.ps1`, then with Blur closed `.\install.ps1`. With the game in another folder than
`F:\Games\BLUR`: `.\install.ps1 -Game "D:\Games\Blur"`. `.\install.ps1 -Remove` takes it out again.

You need Visual Studio 2022 with "Desktop development with C++". Everything has to be 32-bit; the build refuses anything
else.

| | |
| --- | --- |
| `src` | the plugin; `src/lua/prelude.lua` is what scripts see |
| `scripts` | what goes into the game's `scripts` folder besides the plugin |
| `natives` | the reference, as a page and as `.json` |
| `tests` | the test program |
| `tools` | what made the reference; `blur.ps1` sends commands to the running game from outside |
| `third_party` | two small libraries |

Pushing a tag such as `v0.8.0` publishes the zip (`.github/workflows/release.yml`).

### For other plugins

`BlurScriptHook.asi` exports `void __cdecl BlurScriptHookNotify(const char* text, float seconds)`: a short message on the
screen, in UTF-8. Find it with `GetProcAddress` and do without it when it isn't there.

## Thanks

- [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) for the ASI loader,
  [ocornut](https://github.com/ocornut/imgui) for Dear ImGui and
  [TsudaKageyu](https://github.com/TsudaKageyu/minhook) for MinHook.
- The people who took Blur apart before: Aib0t (Bluriest, AMAX-EMU), tobii-dev (blur-lua-loader,
  blur-d3d9-hooks) and 7tg (blur-tr), who showed that `.asi` plugins work in Blur.

Blur belongs to Activision. This project contains no files of the game.
