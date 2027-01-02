#pragma once
// BlurScriptHook.json and the folders the plugin uses.

#include <filesystem>
#include <string>
#include <string_view>

namespace bsh {

struct Settings {
    std::filesystem::path folder;  ///< where BlurScriptHook.asi is (the game's "scripts" folder)
    std::filesystem::path scripts; ///< folder\BlurScriptHook: the .lua files and tuning.json

    int consoleKey = 0x77;       ///< F8, a Windows virtual key code
    float fontSize = 0.0f;       ///< 0: chosen from the screen size
    bool greeting = true;        ///< the short message when the game starts
    bool protectSave = true;     ///< refuse natives that can erase or overwrite the save game
    bool remoteConsole = false;  ///< let other programs on this PC send commands
    std::string pipe = "BlurScriptHook"; ///< the name of the pipe they use
    int secondsPerFrame = 5;     ///< a script that runs longer without wait() is stopped
};

/// Reads the file next to the plugin; whatever is missing keeps its default. When there is none yet, it is written first, with the text `first`:
/// settings::create().
Settings loadSettings(const std::filesystem::path& pluginFile, std::string_view first);

} // namespace bsh
