#pragma once
// BlurScriptHook.ini and the folders the plugin uses.

#include <filesystem>
#include <string>
#include <vector>

namespace bsh {

struct Settings {
    std::filesystem::path folder;  ///< where BlurScriptHook.asi is (the game's "scripts" folder)
    std::filesystem::path scripts; ///< folder\BlurScriptHook: the .lua files and tuning.ini
    std::vector<std::filesystem::path> addOns; ///< "addons" next to Blur.exe, and in `folder`

    int consoleKey = 0x77;       ///< F8, a Windows virtual key code
    float fontSize = 0.0f;       ///< 0: chosen from the screen size
    bool greeting = true;        ///< the short message when the game starts
    bool protectSave = true;     ///< refuse natives that can erase or overwrite the save game
    bool remoteConsole = false;  ///< let other programs on this PC send commands
    std::string pipe = "BlurScriptHook"; ///< the name of the pipe they use
    int secondsPerFrame = 5;     ///< a script that runs longer without wait() is stopped
    bool addOnCarsInAnyEvent = true; ///< also where the event doesn't allow their class
};

/// Reads the ini next to the plugin; whatever is missing keeps its default.
Settings loadSettings(const std::filesystem::path& pluginFile);

} // namespace bsh
