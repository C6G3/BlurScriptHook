# Write scripts

A script is a text file with the extension `.lua`. It can press buttons for you, show text on the screen, change the physics of the game, and move parts
of your car. This guide starts with a script of five lines. No knowledge of programs is necessary for the first examples.

- [Your first script](#your-first-script)
- [Where scripts are, and when they run](#where-scripts-are-and-when-they-run)
- [Example 1: Slow motion for two seconds](#example-1-slow-motion-for-two-seconds)
- [Example 2: Show a value on the screen](#example-2-show-a-value-on-the-screen)
- [Example 3: Change a variable of the game](#example-3-change-a-variable-of-the-game)
- [Example 4: Call a function of the game](#example-4-call-a-function-of-the-game)
- [Example 5: Know what the game does](#example-5-know-what-the-game-does)
- [Example 6: Move parts of your car](#example-6-move-parts-of-your-car)
- [Example 7: A script in an add-on car](#example-7-a-script-in-an-add-on-car)
- [Example 8: Share values with pages and other scripts](#example-8-share-values-with-pages-and-other-scripts)
- [All functions of the plugin](#all-functions-of-the-plugin)
- [If a script does not work](#if-a-script-does-not-work)
- [For your own plugin (C++)](#for-your-own-plugin-c)

## Your first script

1. Open the folder `[game folder]\scripts\BlurScriptHook`.
2. Make a text file with the name `hello.lua`.
3. Write these lines into it, and save the file:

```lua
on_key("F6", function()
    notify("Hello")
end)
```

4. Start Blur. If the game is on, press **F8**, type `reload()` and press Enter.
5. Press **F6**.

The text "Hello" shows in the top left corner.

| Item | Function |
| --- | --- |
| [`on_key("F6", …)`](https://c6g3.github.io/BlurScriptHook/#on_key) | Tells the plugin to run a function each time you press F6. |
| `function() … end` | The function. The game does all lines between `function()` and `end` when you press the key. |
| [`notify("Hello")`](https://c6g3.github.io/BlurScriptHook/#notify) | Shows a message for some seconds. The text must be between `"` and `"`. |

After each change, type `reload()` in the console. You do not start the game again.

## Where scripts are, and when they run

| Where the script is | When it runs |
| --- | --- |
| `[game folder]\scripts\BlurScriptHook` | from the start of the game |
| a folder in this folder, for example `BlurScriptHook\tools` | when a different script gets it with `use("tools/name.lua")` |
| the folder `lua` of an add-on with a car | while you drive this car |
| the folder `lua` of an add-on without a car | from the start of the game |

To set a script to off, put the character `_` at the start of its name: `_hello.lua`.

The download contains some examples that are off: `_hello.lua`, `_slow_motion.lua`, `_hud.lua`, `_doors.lua` and `_watch_screens.lua`.

## Example 1: Slow motion for two seconds

```lua
on_key("B", function()
    game_speed(0.3)
    wait(2000)
    game_speed(1)
end)
```

| Item | Function |
| --- | --- |
| [`game_speed(0.3)`](https://c6g3.github.io/BlurScriptHook/#game_speed) | Sets the speed of the game. `1` is usual, `0.3` is slow, and `2` is two times as fast. |
| [`wait(2000)`](https://c6g3.github.io/BlurScriptHook/#wait) | Waits for 2000 milliseconds. The game continues during this time. |

The names of the keys are `F1` to `F24`, `A`, `7`, `SPACE`, `ENTER`, `LEFT`, `PAGEUP`, `NUMPAD5`. Do not use F7 and F8, because the plugin uses them.

If something must occur only while you hold a key, use [`key_down("B")`](https://c6g3.github.io/BlurScriptHook/#key_down). The script
`_slow_motion.lua` shows how.

## Example 2: Show a value on the screen

```lua
on_frame(function()
    local now = car.now()
    if not now then
        return
    end
    draw_box(0.40, 0.90, 0.20, 0.06, { colour = "000000", opacity = 0.5 })
    draw_text(0.50, 0.91, string.format("%.0f km/h", now.kmh), { size = 1.5, align = "centre" })
end)
```

| Item | Function |
| --- | --- |
| [`on_frame(function)`](https://c6g3.github.io/BlurScriptHook/#on_frame) | Runs the function for each frame. A text or a rectangle stays for only one frame, thus you must make it again each time. |
| [`car.now()`](https://c6g3.github.io/BlurScriptHook/#car.now) | Gives you the values of your car: speed, gear, engine speed, throttle and more. If you do not sit in a car, you get `nil`. BlurTriggers is necessary. |
| `if not now then return end` | Stops the function when there is no car. |
| [`draw_box(x, y, width, height, options)`](https://c6g3.github.io/BlurScriptHook/#draw_box) | Makes a rectangle. `0, 0` is the top left corner of the screen, and `1, 1` is the bottom right corner. |
| [`draw_text(x, y, text, options)`](https://c6g3.github.io/BlurScriptHook/#draw_text) | Writes a text. |
| `string.format("%.0f", …)` | Usual Lua: changes a number into text without decimal digits. |

Do not use `wait()` in `on_frame()`.

For menus and larger displays, a web page has better possibilities: [Make web pages for the game](https://github.com/C6G3/BlurCEF/blob/main/docs/MODDING.md).

## Example 3: Change a variable of the game

The programmers of Blur left 3297 variables in the game. They control the physics, the cameras, the power-ups and more. You can read them and change them:

```lua
on_key("F6", function()
    if tune["Vehicle.Gravity"] < -5 then
        tune["Vehicle.Gravity"] = -1.6
        notify("Gravity of the moon")
    else
        tune.reset("Vehicle.Gravity")
        notify("Usual gravity")
    end
end)
```

| Item | Function |
| --- | --- |
| [`tune["Name"]`](https://c6g3.github.io/BlurScriptHook/#tune) | Reads a variable. |
| `tune["Name"] = value` | Changes it. |
| [`tune.reset("Name")`](https://c6g3.github.io/BlurScriptHook/#tune.reset) | Gives it the value of the game again. |
| [`tune.run("Name")`](https://c6g3.github.io/BlurScriptHook/#tune.run) | Runs one of the 103 commands of the programmers, for example a power-up. |

To find a variable, type `find gravity` in the console, or use the [list of variables](https://c6g3.github.io/BlurScriptHook/#variables).

## Example 4: Call a function of the game

The game has 1103 functions for its own menus. They are called **natives**. A script can call all of them.

```lua
on_key("F6", function()
    if not in_race() then
        notify("Start a race first")
        return
    end
    Amax.RepairVehicle(Amax.GetPlayerVehicleIndex(0))
    notify("The car is repaired. Cars in this race: " .. Amax.GetNumVehicles())
end)
```

| Item | Function |
| --- | --- |
| [`in_race()`](https://c6g3.github.io/BlurScriptHook/#in_race) | `true` during a race. Most natives for cars work only then. |
| [`Amax.GetPlayerVehicleIndex(0)`](https://c6g3.github.io/BlurScriptHook/#Amax.GetPlayerVehicleIndex) | A native. It gives you the number of your car. `0` is the first player on this PC. |
| [`Amax.RepairVehicle(car)`](https://c6g3.github.io/BlurScriptHook/#Amax.RepairVehicle) | A native. It repairs the car with this number. |
| [`Amax.GetNumVehicles()`](https://c6g3.github.io/BlurScriptHook/#Amax.GetNumVehicles) | A native. It gives you the number of cars in the race. |
| `..` | Usual Lua: puts two texts together. |

The [list of natives](https://c6g3.github.io/BlurScriptHook/#natives) describes each of them, with an example. Natives that were tested in the game have the
note "tried in the game". In the console, `help Amax.RepairVehicle` shows the same text.

## Example 5: Know what the game does

`hook()` tells you when the game calls one of its own functions. You can also change the values.

```lua
hook("UIScreen.SetNextScreen", function(original, ...)
    print("The game opens the screen", ...)
    return original(...)
end)
```

| Item | Function |
| --- | --- |
| [`hook("Library.Name", function)`](https://c6g3.github.io/BlurScriptHook/#hook) | Runs your function when the game calls this native. |
| `original` | The function of the game. If you do not call it, the game does not do its work. |
| `...` | All values from the game. |
| [`print(…)`](https://c6g3.github.io/BlurScriptHook/#print) | Writes into the console and into `BlurScriptHook.log`. |

## Example 6: Move parts of your car

These functions use the plugin [BlurTriggers](https://github.com/C6G3/BlurTriggers):

```lua
on_key("F6", function()
    for _, part in ipairs({ "Door Left", "Door Right", "Bonnet", "Boot" }) do
        car.toggle(part)
        wait(200)
    end
end)
```

| Item | Function |
| --- | --- |
| `for _, part in ipairs({ … }) do … end` | Usual Lua: does the lines for each name in the list. |
| [`car.toggle(part)`](https://c6g3.github.io/BlurScriptHook/#car.toggle) | Opens the part when it is closed, and closes it when it is open. |

These functions are related. The [guide for triggers](https://github.com/C6G3/BlurTriggers/blob/main/docs/MODDING.md) shows how a click runs them.

| Function | Use it for |
| --- | --- |
| [`car.open`](https://c6g3.github.io/BlurScriptHook/#car.open), [`car.close`](https://c6g3.github.io/BlurScriptHook/#car.close), [`car.slide`](https://c6g3.github.io/BlurScriptHook/#car.slide), [`car.loosen`](https://c6g3.github.io/BlurScriptHook/#car.loosen) | doors, lids and windows |
| [`car.animate`](https://c6g3.github.io/BlurScriptHook/#car.animate) | an animation from Blender, for example a roof |
| [`car.turn`](https://c6g3.github.io/BlurScriptHook/#car.turn), [`car.shift`](https://c6g3.github.io/BlurScriptHook/#car.shift) | needles, fans, engines, wings |
| [`car.light`](https://c6g3.github.io/BlurScriptHook/#car.light) | lights in the cabin |
| [`car.sound`](https://c6g3.github.io/BlurScriptHook/#car.sound), [`car.loop`](https://c6g3.github.io/BlurScriptHook/#car.loop) | sounds |

## Example 7: A script in an add-on car

Put the script into the folder `lua` of the add-on. It runs while the player drives this car. When the player changes the car, the script waits, and the
plugin sets all variables back.

This wing goes up at 100 km/h. The full script is `lua\wing.lua`:

```lua
local up = 0

on_frame(function(seconds)
    local now = car.now()
    if not now then
        return
    end
    local target = now.kmh > 100 and 1 or 0
    up = up + (target - up) * math.min(1, seconds * 2)
    car.shift("Wing Back", 0, 0.12 * up, 0)
end)
```

| Item | Function |
| --- | --- |
| `seconds` | The time since the last frame. With it, the movement has the same speed on all PCs. |
| `now.kmh > 100 and 1 or 0` | Usual Lua: 1 when the speed is more than 100 km/h, and 0 when it is not. |
| [`car.shift("Wing Back", 0, 0.12 * up, 0)`](https://c6g3.github.io/BlurScriptHook/#car.shift) | Moves the part `e_wing_back` up by a maximum of 0.12 meters. Your 3D model must have this part. If it does not have it, nothing moves. |

A script of an add-on comes from a different person. Thus it can use only a part of the functions:

| Permitted | Not permitted |
| --- | --- |
| `car`, `cef`, `electrics`, `music`, `files`, `use`, `on_key`, `on_frame`, `start`, `wait`, `draw_text`, `draw_box`, `notify`, `print`, `game_speed`, `in_race`, `addon_cars` | `hook`, `command`, `game` |
| natives that read data: `Amax.Get…`, `Amax.Is…`, `Amax.SP_…`, `GameData.Get…`, and `Amax.RepairVehicle` | natives that change menus, the profile or the network |
| variables for physics, cameras, graphics, power-ups and sound | `tune.save()` and all other variables |

Add-ons can use the files of each other: [Shared files](https://github.com/C6G3/BlurAddOns/blob/main/docs/SHARED-FILES.md).

## Example 8: Share values with pages and other scripts

`electrics.values` is one table for all scripts, web pages and plugins. It contains the values of your car, and all values that somebody adds. The plugin
[BlurAddOns](https://github.com/C6G3/BlurAddOns) 0.17 is necessary.

```lua
on_key("F6", function()
    electrics.toggle("hazard")
end)

on_frame(function()
    electrics.values.too_fast = (electrics.values.kmh or 0) > 200
end)
```

| Item | Function |
| --- | --- |
| [`electrics.toggle("hazard")`](https://c6g3.github.io/BlurScriptHook/#electrics.toggle) | Sets the hazard lights to on when they are off, and to off when they are on. |
| [`electrics.values.kmh`](https://c6g3.github.io/BlurScriptHook/#electrics.values) | Reads a value. This is the speed in km/h. |
| `or 0` | Usual Lua: 0 when there is no value, because you do not sit in a car. |
| `electrics.values.too_fast = …` | Writes a value. If there is no such value, this makes it. A page can then use `electrics.values.too_fast`. |

A value can also be a text or a table. The guide [Shared values](https://github.com/C6G3/BlurAddOns/blob/main/docs/SHARED-VALUES.md) shows all values, with
examples for Lua, HTML, `.ini` files and C++.

## All functions of the plugin

Each name is a link to its description with an example.

| Group | Functions |
| --- | --- |
| Time | [`wait`](https://c6g3.github.io/BlurScriptHook/#wait), [`start`](https://c6g3.github.io/BlurScriptHook/#start), [`game_speed`](https://c6g3.github.io/BlurScriptHook/#game_speed), [`on_frame`](https://c6g3.github.io/BlurScriptHook/#on_frame) |
| Keys | [`on_key`](https://c6g3.github.io/BlurScriptHook/#on_key), [`key_down`](https://c6g3.github.io/BlurScriptHook/#key_down), [`grab_keys`](https://c6g3.github.io/BlurScriptHook/#grab_keys) |
| Screen | [`notify`](https://c6g3.github.io/BlurScriptHook/#notify), [`draw_text`](https://c6g3.github.io/BlurScriptHook/#draw_text), [`draw_box`](https://c6g3.github.io/BlurScriptHook/#draw_box) |
| Game | [`in_race`](https://c6g3.github.io/BlurScriptHook/#in_race), [`tune`](https://c6g3.github.io/BlurScriptHook/#tune), [`hook`](https://c6g3.github.io/BlurScriptHook/#hook), [`addon_cars`](https://c6g3.github.io/BlurScriptHook/#addon_cars), [`game`](https://c6g3.github.io/BlurScriptHook/#game) |
| Your car | `car.…`: see [example 6](#example-6-move-parts-of-your-car). Also [`car.now`](https://c6g3.github.io/BlurScriptHook/#car.now), [`car.is_open`](https://c6g3.github.io/BlurScriptHook/#car.is_open), [`car.position`](https://c6g3.github.io/BlurScriptHook/#car.position), [`car.label`](https://c6g3.github.io/BlurScriptHook/#car.label) |
| Shared values | [`electrics.values`](https://c6g3.github.io/BlurScriptHook/#electrics.values), [`electrics.toggle`](https://c6g3.github.io/BlurScriptHook/#electrics.toggle), [`electrics.all`](https://c6g3.github.io/BlurScriptHook/#electrics.all) |
| Music | [`music.track`](https://c6g3.github.io/BlurScriptHook/#music.track), [`music.skip`](https://c6g3.github.io/BlurScriptHook/#music.skip) |
| Web pages | [`cef.open`](https://c6g3.github.io/BlurScriptHook/#cef.open), [`cef.screen`](https://c6g3.github.io/BlurScriptHook/#cef.screen) |
| Files and scripts | [`use`](https://c6g3.github.io/BlurScriptHook/#use), [`files.list`](https://c6g3.github.io/BlurScriptHook/#files.list), [`files.exists`](https://c6g3.github.io/BlurScriptHook/#files.exists), [`files.read`](https://c6g3.github.io/BlurScriptHook/#files.read) |
| Console | [`print`](https://c6g3.github.io/BlurScriptHook/#print), [`show`](https://c6g3.github.io/BlurScriptHook/#show), [`command`](https://c6g3.github.io/BlurScriptHook/#command), [`reload`](https://c6g3.github.io/BlurScriptHook/#reload) |

## If a script does not work

1. Press **F8**, and type `scripts`. You see all scripts. An error has a red color, with the number of the line.
2. Correct the line, and save the file.
3. Type `reload()`.

| What you see | Cause |
| --- | --- |
| `attempt to index a nil value` | The value is not available at this time, for example `car.now()` when there is no car. Do a check with `if`. |
| `… doesn't exist. Did you mean …?` | The name of a native is incorrect. |
| `… isn't for the scripts of add-ons` | See [example 7](#example-7-a-script-in-an-add-on-car). |
| The script is not in the list. | It is not in the correct folder, or its name starts with `_`. |

One script with an error does not stop the other scripts or the game.

You cannot play online while plugins are active, thus scripts do not run there. See [Online play](../README.md#online-play).

## For your own plugin (C++)

BlurScriptHook exports these functions. Get them with `GetProcAddress`.

| Function | What it does |
| --- | --- |
| `void BlurScriptHookNotify(const char* text, float seconds)` | Shows a message, as `notify()` does. |
| `void BlurScriptHookTrigger(int car, const char* script, const char* function, const char* part, const char* event, float amount, …)` | Runs a function of a script. BlurTriggers uses it. The full declaration is in [src/Plugin.cpp](../src/Plugin.cpp). |

Other programs on the same PC can send a line to the console. To permit it, write `Enabled=1` below `[Remote]` in
`[game folder]\scripts\BlurScriptHook.ini`. The programs then use the pipe `\\.\pipe\BlurScriptHook`.

## Related guides

| Guide | Subject |
| --- | --- |
| [List of all functions](https://c6g3.github.io/BlurScriptHook/) | All natives, variables, commands and functions of the plugins, with more than 30 scripts that you can copy. |
| [Make triggers](https://github.com/C6G3/BlurTriggers/blob/main/docs/MODDING.md) | A click on the car runs your function. |
| [Make web pages for the game](https://github.com/C6G3/BlurCEF/blob/main/docs/MODDING.md) | Windows and displays with HTML. |
| [Make an add-on car](https://github.com/C6G3/BlurAddOns/blob/main/docs/MAKE-A-CAR.md) | A car of your own that contains scripts. |
| [Shared files](https://github.com/C6G3/BlurAddOns/blob/main/docs/SHARED-FILES.md) | Use the files of a different add-on. |
| [Shared values](https://github.com/C6G3/BlurAddOns/blob/main/docs/SHARED-VALUES.md) | `electrics.values`: one table for scripts, pages and plugins. |
