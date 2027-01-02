# BlurScriptHook

BlurScriptHook is a plugin for Blur (2010, PC). It adds a console to the game, and it runs your own scripts. It does not change the files of the game.

![The console above a race](docs/console.png)

**All functions of the game are on one page: [c6g3.github.io/BlurScriptHook](https://c6g3.github.io/BlurScriptHook/).** The page describes 1103 functions
(natives), 3297 variables and 103 commands of the game, and all functions of the plugins. It has a search, and more than 30 scripts that you can copy.

[![The page with all functions](docs/natives.png)](https://c6g3.github.io/BlurScriptHook/)

These words have a special meaning in the guides:

| Word | Meaning |
| --- | --- |
| **script** | A text file with the extension `.lua`. It contains instructions for the game. |
| **native** | A function of the game itself, for example `Amax.RepairVehicle`. |
| **variable** | A value of the game that you can change, for example `Vehicle.Gravity`. |
| **console** | A window in the game where you type instructions. **F8** opens it. |
| **plugin** | A file with the extension `.asi`. It gives the game new functions. |
| `[game folder]` | The folder that contains `Blur.exe`. |

## The download contains five plugins

You install all of them at the same time. They operate together, but each of them also operates without the others.

| Plugin | What it does | Its own page |
| --- | --- | --- |
| **BlurScriptHook** | The console, and Lua scripts. | this page |
| **BlurAddOns** | New cars. Add-ons can use the files of each other. | [github.com/C6G3/BlurAddOns](https://github.com/C6G3/BlurAddOns) |
| **BlurTriggers** | Click on the car to open doors, bonnet and boot. Buttons and knobs in add-on cars. | [github.com/C6G3/BlurTriggers](https://github.com/C6G3/BlurTriggers) |
| **BlurCef** | Web pages on the dashboard and in windows above the game. | [github.com/C6G3/BlurCEF](https://github.com/C6G3/BlurCEF) |
| **BlurAdvancedCamera** | The seat of the driver, a camera that flies, and a driver who can walk. | [github.com/C6G3/BlurAdvancedCamera](https://github.com/C6G3/BlurAdvancedCamera) |

To get only one plugin, go to its own page. To remove one plugin, delete its files in `[game folder]\scripts`. Their names start with the name of the plugin.

## Install the plugins

Version 1.2 of Blur is necessary. BlurCef also uses a 64-bit Windows 10 or 11.

1. Download the newest `BlurScriptHook-….zip` from the [Releases](https://github.com/C6G3/BlurScriptHook/releases) page.
2. Close Blur.
3. Unzip the file into `[game folder]`.
4. If Windows shows a message about `winmm.dll`, replace this file.
5. Start Blur. A message in the top left corner shows the version, and the key of the console.

To install a newer version, do the same steps. If you changed an example script, give it a different name first. Your settings stay.
Versions before 0.18 used the name `dinput8.dll` for `winmm.dll`. If no other mod uses `dinput8.dll`, delete this file.

| File | Function |
| --- | --- |
| `[game folder]\winmm.dll` | Loads plugins into the game. This is the 32-bit version of Ultimate ASI Loader. |
| `[game folder]\scripts\BlurScriptHook.asi` | The plugin. |
| `[game folder]\scripts\BlurScriptHook.json` | Your [settings](#settings). The plugin makes this file when the game starts for the first time. |
| `[game folder]\scripts\BlurScriptHook` | The folder for your scripts. It also contains the page with all functions, `natives.html`. |
| `[game folder]\addons` | The folder for add-on cars. |

The download has approximately 155 MB, because BlurCef contains a full browser.

## The keys

| Key | Function | From |
| --- | --- | --- |
| F8 | The console, the list of natives, the variables and your scripts. | BlurScriptHook |
| F7 | A test menu: `test_dear_imgui_menu`. It gives you power-ups, slow motion and more. | a script |
| F9 | A test window: `test_html_menu`. | a script, with BlurCef |
| C | The subsequent camera. | BlurAdvancedCamera |
| F | Go out of the car, or get into it. | BlurAdvancedCamera |
| mouse | A pointer that opens doors. | BlurTriggers |

The two test menus are rough tests. They show what a script can do. Their files are `test_dear_imgui_menu.lua` and `test_html_menu.lua`.

![The test menu during a race](docs/test_dear_imgui_menu.png)

## Use the console

Press **F8**, type an instruction, and press Enter. The Tab key completes a name. The up arrow shows the instructions that you typed before.

| Type this | Result |
| --- | --- |
| `help` | all commands |
| `natives repair` | all natives about "repair" |
| `help Amax.RepairVehicle` | the description of a native or a variable |
| `Amax.GetNumVehicles()` | calls a native, and shows its result |
| `find gravity` | all variables about "gravity" |
| `set Vehicle.Gravity -3` | changes a variable |
| `reset Vehicle.Gravity` | gives a variable the value of the game again |
| `save` | keeps your changes for the subsequent start of the game |
| `speed 0.3` | slow motion. `speed 1` is the usual speed. |
| `scripts` | all scripts, also those of add-ons, and when each of them starts |
| `reload()` | loads all scripts again after you changed one |

These items are a good start. All of them were tested in the game:

| Item | Function |
| --- | --- |
| `Vehicle.Gravity` | -9.8 is usual, and 0 is no gravity |
| `Perks.Gift.Any.Type`, then `run Perks.Gift.Any.GrantPerk` | gives you a power-up |
| `Perks.Gift.Any.Replenish` | you keep a power-up after you use it |
| `run Perks.Nitrous.Debug.SavePosition`, `run Perks.Nitrous.Debug.LoadPosition` | saves your position, and puts you back to it |
| `Amax.SpectateVehicle(3)` | shows a different car. Your car is 0 in single player. |
| `Camera2.CameraChoice` | the cameras of the programmers, for example `FlyCamera`. `GameFeed` is usual. |
| `Cheats.NumEventLaps` | the number of laps in the subsequent race |

## Write your own scripts

A script is a text file in `[game folder]\scripts\BlurScriptHook`. Your first script has only three lines. The guide describes each line of its examples:

| You want to | See |
| --- | --- |
| write your first script | [Write scripts](docs/MODDING.md#your-first-script) |
| show text on the screen | [Example 2](docs/MODDING.md#example-2-show-a-value-on-the-screen) |
| change the physics | [Example 3](docs/MODDING.md#example-3-change-a-variable-of-the-game) |
| call a function of the game | [Example 4](docs/MODDING.md#example-4-call-a-function-of-the-game) |
| open doors, turn needles, play sounds | [Example 6](docs/MODDING.md#example-6-move-parts-of-your-car) |
| run a function when you click on the car | [Make triggers](https://github.com/C6G3/BlurTriggers/blob/main/docs/MODDING.md) |
| make a menu with HTML | [Make web pages for the game](https://github.com/C6G3/BlurCEF/blob/main/docs/MODDING.md) |
| put a script into an add-on car | [Example 7](docs/MODDING.md#example-7-a-script-in-an-add-on-car) and [Make an add-on car](https://github.com/C6G3/BlurAddOns/blob/main/docs/MAKE-A-CAR.md) |
| use a file of a different add-on | [Shared files](https://github.com/C6G3/BlurAddOns/blob/main/docs/SHARED-FILES.md) |
| find a function | [List of all functions](https://c6g3.github.io/BlurScriptHook/) |

The download contains one more script that is on: `living_cars.lua`. In add-on cars with an engine part, it moves the engine as if the engine vibrates, and it moves the
paddles of the gearbox. To set it to off, put the character `_` at the start of its name.

## Settings

The plugin writes this file at the first start: `[game folder]\scripts\BlurScriptHook.json`. Open it with a text editor, change a value, and save the file. Then
start the game again.

```json
{
    "console": { "key": "F8", "font_size": 0, "greeting": true },
    "safety": { "protect_save": true, "seconds_per_frame": 5 },
    "remote": { "enabled": false }
}
```

| Group | Name | Function |
| --- | --- | --- |
| `console` | `key` | The key that opens the console, for example `F8`, `H`, `7`, `HOME`, `INSERT`, `TILDE` or `NUMPAD0`. |
| `console` | `font_size` | The height of the letters in pixels. With `0`, the plugin selects the height. |
| `console` | `greeting` | `true`: a short message shows when the game starts. |
| `safety` | `protect_save` | `true`: functions that can change or delete your saved game are not permitted. |
| `safety` | `seconds_per_frame` | The plugin stops a script that operates for this number of seconds without `wait`. Thus a script cannot freeze the game. |
| `remote` | `enabled` | `true`: other programs on this PC can send commands to the game. See [Commands from other programs](docs/MODDING.md#commands-from-other-programs). |

If a name is not in the file, its usual value applies. An error in the file is in `BlurScriptHook.log`, with the number of the line.

## Safety

| Subject | Data |
| --- | --- |
| **Online** | Not possible while plugins are active. See [Online play](#online-play). |
| **Local network** | Scripts run only on your PC. The other players do not have to install the plugin. |
| **Your saved game** | Functions that can delete or change it are not permitted. To permit them, set `"protect_save": false` in the [settings](#settings). |
| **Errors** | An error in a script does not stop the game or other scripts. Some natives operate only during a race. |
| **Scripts of add-ons** | They cannot change menus, your profile, the network or files. |

> [!CAUTION]
> Make a copy of your saved game before you use natives that you do not know. The plugin cannot prevent all damage.

## Online play

You cannot play online while plugins are active. If you select **online** in the multiplayer menu, Blur shows this message:

![The message "ASI loader detected" in the menu of Blur](docs/online.jpg)

To play online:

1. Close Blur.
2. In `[game folder]`, change the name `winmm.dll` to `winmm.dll.bak`. All plugins are then off.
3. Start Blur.

To use the plugins again, close Blur, and remove `.bak` from the name. Single player, split-screen and the local network are always possible.

## If something is incorrect

First, open `[game folder]\scripts\BlurScriptHook.log`. The plugin writes this file again each time the game starts.

| What you see | Cause | What you do |
| --- | --- | --- |
| There is no message at the start, and no log file. | The game did not load the plugin. | Put `winmm.dll` from the zip file next to `Blur.exe` again. Some antivirus programs delete this file. Blur is a 32-bit program. A 64-bit `winmm.dll` does not work. |
| "This is not the Blur.exe the plugin was made for" | Your game does not have version 1.2. | Install version 1.2 of Blur. |
| A script does nothing. | The script has an error, or it is off. | See [If a script does not work](docs/MODDING.md#if-a-script-does-not-work). |
| A car, a door or a page does not work. | A different plugin does this. | See the page of the plugin in [the table above](#the-download-contains-five-plugins). |

If this does not help you, [write to us](https://github.com/C6G3/BlurScriptHook/issues), and add the log file.

The plugin and the AMAX online mod can be in the same game folder.

## Tests

These items were tested in the game in December 2026:

- the console, power-ups, repair, slow motion, gravity, cameras and laps
- scripts of add-ons, in folders and in `.pak` files
- `reload()` during a race
- the two test menus
- the song of the race, and a different song

Two items had no effect: `Game.Debug.NumAdditionalCars` in a race of the career, and `Vehicle.Components.Damage.ApplyDamage`. The page with all functions
shows which natives were tested. The descriptions of the others come from the code of the game.

## Thanks

- [ThirteenAG](https://github.com/ThirteenAG/Ultimate-ASI-Loader) made Ultimate ASI Loader, the `winmm.dll` in the zip file.
- [ocornut](https://github.com/ocornut/imgui) made Dear ImGui.
- [TsudaKageyu](https://github.com/TsudaKageyu/minhook) made MinHook.
- Aib0t (Bluriest, AMAX-EMU), tobii-dev (blur-lua-loader, blur-d3d9-hooks) and 7tg (blur-tr) did the first work on Blur.

Blur is the property of Activision. This project contains no files of the game. To build the plugin, see [docs/BUILDING.md](docs/BUILDING.md).
