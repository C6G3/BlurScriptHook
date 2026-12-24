# BlurScriptHook

ASI plugin that adds a console, the game's own functions (natives) and your own Lua scripts to Blur (2010, PC).

![The console](docs/console.png)

Blur's menus and HUD are written in Lua, and the engine offers them 1,103 functions. The developers
also left 3,297 tuning variables and 103 commands of their own in the game, and it still reads most of
them. The plugin runs inside that same Lua, so the console and your scripts can use all of it.

**Look things up: open [`natives/index.html`](natives/index.html)** in your browser. It has every
function, variable and command, with search.

![The reference](docs/natives.png)

## Install

1. In PowerShell, in this folder: `.\build.ps1`
2. Close Blur, then `.\install.ps1`. With the game in another folder: `.\install.ps1 -Game "D:\Games\Blur"`
3. Start Blur. A message in the top left corner says that the plugin runs.

Blur needs an ASI loader for this. You have one already: `dinput8.dll` next to `Blur.exe` is
[Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader). It loads every `.asi` file
in the `scripts` folder, as long as the file is **32-bit**, because Blur is a 32-bit game. It skips a
64-bit one without a word.

To take the plugin out again: `.\install.ps1 -Remove`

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
| `addon_cars()` | the cars from add-on packs: `id` and `pack` of each |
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

## Add-on cars

New cars next to the game's own. Each has a folder of its own in **`F:\Games\BLUR\addons`**:

| | |
| --- | --- |
| `addons\chiron\*.bin` | what the game knows about the car: its class, how it drives, its colours, its maker |
| `addons\chiron\models\vehicles\chiron.model` | the 3D model, and in `wheels` its rims |
| `addons\chiron\audio` | what its engine and exhaust sound like |
| `addons\chiron\ui\data\chiron.bpr` | pictures for the menus: the car, and the maker's logo |
| `addons\chiron\loc\chiron.loc` | its name |

When the game starts, the plugin lets it read all this together with its own data; the log says what came along.
An add-on can only add. One that would replace something of the game is refused, and the game's files stay as they
are. To take a car out, delete its folder, or put a `_` in front of the name to switch it off.

**One file for others:** `python tools\make_pak.py F:\Games\BLUR\addons\chiron` packs the folder into `addons\chiron.pak`.
Whoever has this plugin only puts that file into their own `addons` folder. You keep the folder, because loose files are
easier to change; when both are there, the folder counts.

**Choose the car like any other:** it is in the garage and in the choice of cars before a race, in its class and unlocked
from the start. Where the game draws its own cars as blue silhouettes, an add-on car shows its picture. It can drive in
every event, also where the event doesn't allow its class; `AnyEvent=0` in `scripts\BlurScriptHook.ini` changes that. The
trainer (F7, "Race in an add-on car") puts you into one even where the game chooses the car for you.

### Making one

You need [Python](https://www.python.org/) with Pillow and NumPy (`pip install pillow numpy`).

```
python tools\make_car.py list                                              the game's cars, colours and sounds
python tools\make_car.py new addons\mycar --from Koenigsegg_CCXR_Stock      starts a car as a copy of one of the game's
python tools\make_car.py build addons\mycar                                puts it into the game
```

`new` writes three files that you can read and change: `car.json` (name, maker, class, colours, cameras and everything
else), `handling.json` (weight, engine, gears, tyres) and `hinges.json` (where doors and bumpers swing). In `car.json` you
also name the car's files: `model` and `wheels` (3D models of Blur), `picture` and `badge` (`.png`). What you leave
empty stays that of the car it was made from. `addons\chiron` is a complete example.

The models come out of Blender with the guides in 26Viewer's folder `agents\blur`. `tools\make_wheel.py` makes the rims
out of a wheel from elsewhere, without Blender. `python tests\packs.py "F:\Games\BLUR"` has the game's own code read your
add-ons without starting the game; with `--packed`, as one file each.

**Its own sound:** with a `sound.json` in the folder, the car sounds like the engine in your recordings: one of it standing
still, one with the revs going up, one going down, for the engine and the exhaust. The sound file of a car from GTA V
(`.awc`) has them all. `tools\make_sound.py` cuts the loops out that the game needs, and explains the file;
`addons\chiron\sound.json` is an example. To listen before you start the game:

```
python tools\make_sound.py addons\mycar build\mycar.wav      up to 7,000 rpm and back
python tools\make_sound.py Dodge_V10 build\viper.wav          the same with a sound of the game, to compare
```

Limits: the game has room for the pictures of 5 add-ons. In the garage every car plays one of the game's engines, because
they share one file there; `AudioGarageID` in `car.json` says which. A `gamedata` folder is left out, because the game
checks the signature of those files.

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
cameras, the number of laps, and an add-on car with a 3D model of its own (in the menu and in a whole race).
`.\tools\blur.ps1 -File tests\race_test.lua` does most of it again with you at the wheel.

Not tried in the running game yet: an add-on's sound, rims, pictures and texts, and choosing it before a race. The game's own
code reads and finds all of them (`tests\packs.py`).

Two things had no effect and are marked so in the reference: extra cars in a career race
(`Game.Debug.NumAdditionalCars`) and `Vehicle.Components.Damage.ApplyDamage`. Everything else in the reference
follows from reading the game's code and may turn out differently.

`.\build.ps1 -Test` checks the plugin without the game: it loads your `Blur.exe` and the ASI loader into a
test program, starts the game's real Lua with its real functions and variables, and plays through the
console, the scripts and the menu. Close the game first.

The descriptions in the reference come from three places: the game's own error messages (366 functions),
how the game's scripts call a function (834), and the game's code. A few functions have hand-written notes.

## Folders

| | |
| --- | --- |
| `src` | the plugin; `src/lua/prelude.lua` is what scripts see, `src/lua/addon_cars.lua` puts add-on cars into the menus |
| `scripts` | what goes into the game's `scripts` folder besides the plugin |
| `natives` | the reference, as a page and as `.json` |
| `tests` | the test program |
| `addons` | the sources of add-on cars |
| `tools` | what made the reference, and what makes add-on cars; `blur.ps1` sends commands to the running game from outside |
| `third_party` | two small libraries |

To build you need Visual Studio 2022 with "Desktop development with C++". Everything has to be
32-bit; the build refuses anything else.

## Thanks

- [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) for the ASI loader,
  [ocornut](https://github.com/ocornut/imgui) for Dear ImGui and
  [TsudaKageyu](https://github.com/TsudaKageyu/minhook) for MinHook.
- The people who took Blur apart before: Aib0t (Bluriest, AMAX-EMU), tobii-dev (blur-lua-loader,
  blur-d3d9-hooks) and 7tg (blur-tr), who showed that `.asi` plugins work in Blur.

Blur belongs to Activision. This project contains no files of the game.
