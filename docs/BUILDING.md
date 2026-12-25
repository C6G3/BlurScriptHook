# Building BlurScriptHook

For players there is nothing to build: the [Releases](https://github.com/C6G3/BlurScriptHook/releases) have everything.

You need Visual Studio 2022 with "Desktop development with C++". In PowerShell, in the folder of the project:

```
.\build.ps1                                 builds the plugin and gets the ASI loader, both into the folder dist
.\install.ps1 -Game "[game folder]"         puts them into the game (close it first)
.\install.ps1 -Game "[game folder]" -Remove takes the plugin out again
```

Everything has to be 32-bit, like the game; the build refuses anything else.

## Tests

`.\build.ps1 -Test -Game "[game folder]"` tries the plugin without starting the game (close it first): it loads your
`Blur.exe` and the ASI loader into a test program, starts the game's real Lua with its real functions and variables, and
plays through the console, the scripts and the menu. Nothing in the folder of the game changes.

`.\tools\blur.ps1 -File tests\race_test.lua` tries most of the things in the README in the running game, with you at the
wheel.

## What is where

| | |
| --- | --- |
| `src` | the plugin; `src/lua/prelude.lua` is what scripts see |
| `scripts` | what goes into the game's `scripts` folder besides the plugin |
| `natives` | the reference: `index.html` is the page, the `.json` files what the game's program says |
| `natives/descriptions` | what every function, variable, command and enum does, in plain text |
| `natives/recipes.lua`, `natives/script_helpers.lua` | the scripts to copy, and the plugin's own functions |
| `tests` | the test program |
| `tools` | what made the reference; `blur.ps1` sends commands to the running game from outside |
| `third_party` | two small libraries, and the licence of the ASI loader |

## The reference

After a change in `natives/descriptions`, `natives/recipes.lua` or `natives/script_helpers.lua`:

```
python tools/native_descriptions.py    everything has a description, and none is left over
python tools/make_page.py              makes natives/index.html and the texts inside the plugin
```

Every name the recipes and descriptions mention has to exist, and the test program runs all recipes and examples. When the
new `natives/index.html` is pushed, `.github/workflows/reference.yml` puts it online at
https://c6g3.github.io/BlurScriptHook/ (the branch `gh-pages`).

`tools/make_natives.py` made the `.json` files from `Blur.exe`: from the game's own error messages (366 functions), from how
its scripts call a function (834) and from its code. `tools/native_facts.py` has what a person had to find out.

## For other plugins

`BlurScriptHook.asi` exports `void __cdecl BlurScriptHookNotify(const char* text, float seconds)`: a short message on the
screen, in UTF-8. Find it with `GetProcAddress` and do without it when it isn't there.

## A release

1. The version stands in `CMakeLists.txt`; `docs/releases/v<version>.md` is what the page of the release says.
2. Pushing a tag such as `v0.9.0` builds the zip and publishes it (`.github/workflows/release.yml`).

The ASI loader isn't a part of this repository: `tools/get_loader.ps1` takes the 32-bit `dinput8.dll` out of an official
release of [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) and compares its checksum.
