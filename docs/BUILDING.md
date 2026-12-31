# Build BlurScriptHook

This guide is for developers. A player does not build the plugin: the [Releases](https://github.com/C6G3/BlurScriptHook/releases) contain all files.

`[game folder]` is the folder that contains `Blur.exe`.

## Build and install

Visual Studio 2022 with **Desktop development with C++** is necessary.

1. Open PowerShell in the folder of the project.
2. Build the plugin:

   ```powershell
   .\build.ps1
   ```

   The plugin and the ASI loader are then in the folder `dist`.
3. Close the game.
4. Put the files into the game:

   ```powershell
   .\install.ps1 -Game "[game folder]"
   ```

To remove the plugin, close the game, and use this command:

```powershell
.\install.ps1 -Game "[game folder]" -Remove
```

The game is a 32-bit program. Thus all files must be 32-bit. If a file is not 32-bit, the build stops with an error.

## Do the tests

**Without the game:**

1. Close the game.
2. Use this command:

   ```powershell
   .\build.ps1 -Test -Game "[game folder]"
   ```

A test program loads your `Blur.exe` and the ASI loader. It starts the Lua of the game with all functions and variables, and examines the console, the
scripts and the menu. No file in `[game folder]` changes.

**In the game:**

1. In `[game folder]\scripts\BlurScriptHook.ini`, write `Enabled=1` below `[Remote]`.
2. Start the game.
3. Use this command:

   ```powershell
   .\tools\blur.ps1 -File tests\race_test.lua
   ```

4. Start a race. The test tells you what to do, and asks what you see. Press **F9** for yes, and **F11** for no.

The results are in `BlurScriptHook.log`. `tools\blur.ps1` can also send one line of Lua, for example `.\tools\blur.ps1 "Amax.GetNumVehicles()"`.

## The folders of the project

| Folder or file | Contents |
| --- | --- |
| `src` | the plugin |
| `src/lua/prelude.lua` | the functions that the plugin gives to scripts |
| `scripts` | the files for the folder `scripts` of the game |
| `natives` | the list of all functions. `index.html` is the page. The `.json` files contain data from `Blur.exe`. |
| `natives/descriptions` | a description of each function, variable, command and enum |
| `natives/recipes.lua` | the examples that you can copy |
| `natives/script_helpers.lua` | the descriptions of the functions that the plugin adds |
| `tests` | the test program |
| `tools` | the programs that make the list of functions, and `blur.ps1` |
| `third_party` | two small libraries, and the license of the ASI loader |

## Change the list of functions

1. Change a file in `natives/descriptions`, or change `natives/recipes.lua` or `natives/script_helpers.lua`.
2. Make sure that each item has a description:

   ```powershell
   python tools/native_descriptions.py
   ```

3. Make the page and the texts for the console:

   ```powershell
   python tools/make_page.py
   ```

   If a text contains the name of a function that is not in the game, this program stops with an error.
4. Build the plugin again, and do the tests. The test program also starts all examples.
5. Push the change to `main`. GitHub then puts the page on <https://c6g3.github.io/BlurScriptHook/>.

`tools/make_natives.py` made the `.json` files from three sources:

- the error messages in `Blur.exe` (366 functions)
- the scripts of the game that call a function (834 functions)
- the code of `Blur.exe`

`tools/native_facts.py` contains facts that a person found.

## Use BlurScriptHook from a different plugin

`BlurScriptHook.asi` has this function for other `.asi` plugins:

```cpp
void __cdecl BlurScriptHookNotify(const char* text, float seconds);
```

It shows a short message on the screen. `text` is the message in UTF-8. `seconds` is the time for which the message stays.

This is an example:

```cpp
using Notify = void(__cdecl*)(const char*, float);

if (const HMODULE hook = GetModuleHandleW(L"BlurScriptHook.asi"))
    if (const auto notify = reinterpret_cast<Notify>(GetProcAddress(hook, "BlurScriptHookNotify")))
        notify("Hello from my plugin", 4);
```

- `GetModuleHandleW` finds the plugin in the game. It gives 0 if BlurScriptHook is not there. Then the example does nothing.
- `GetProcAddress` finds the function by its name.
- The last line shows the message for 4 seconds.

## Make a release

The `.zip` file of a release also contains BlurAddOns, BlurTriggers, BlurCef and BlurAdvancedCamera.

1. If one of these four plugins has a new version, make its release first. `tools/add_plugins.ps1` uses the newest release of each plugin.
2. Write the new version into `CMakeLists.txt`.
3. Write the changes into `docs/releases/v<version>.md`. GitHub shows this text on the page of the release.
4. Commit the files, and push them to `main`.
5. Push a tag with the name of the version, for example `v0.18.0`.

`.github/workflows/release.yml` then makes the `.zip` file and the release.

## The ASI loader

The ASI loader is not in this repository. `tools/get_loader.ps1` gets the 32-bit version from an official release of
[Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), and compares its checksum. Then it changes the name from `dinput8.dll` to
`winmm.dll`. Other mods for Blur use the name `dinput8.dll`, and AMAX uses the name `d3d9.dll`.
