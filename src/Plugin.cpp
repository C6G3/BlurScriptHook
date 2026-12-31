// BlurScriptHook.asi: a plugin for Blur (2010, PC) that runs commands and Lua scripts inside the
// game. An .asi file is an ordinary DLL; the ASI loader (winmm.dll) loads it into the game and
// calls InitializeASI().

#include "Display.hpp"
#include "GameCheck.hpp"
#include "Guard.hpp"
#include "Hook.hpp"
#include "Log.hpp"
#include "Music.hpp"
#include "NativeList.hpp"
#include "OnlineLock.hpp"
#include "Overlay.hpp"
#include "RemoteConsole.hpp"
#include "ScriptHost.hpp"
#include "Settings.hpp"
#include "game/Addresses.hpp"
#include "resource.h"
#include "version.h"

#include <windows.h>

#include <algorithm>
#include <mutex>
#include <string_view>

namespace {

HMODULE g_module = nullptr;

/// Everything the plugin consists of. Lives until the game ends.
struct Plugin {
    bsh::Settings settings;
    bsh::NativeList natives;
    bsh::Display display;
    bsh::ScriptHost host;
    bsh::Overlay overlay;

    Plugin(const bsh::Settings& chosen, std::string_view prelude, std::string_view nativeList)
        : settings(chosen), natives(nativeList), host(settings, prelude, natives, display), overlay(host, natives, display)
    {
    }
};
Plugin* g_plugin = nullptr;

// The game's functions that the plugin steps into. They belong to C++ objects ("this" is in
// ECX); __fastcall with an unused second argument is how a plain function takes their place.
void(__fastcall* g_runConsole)(void* ui, void*) = nullptr;
void(__fastcall* g_scriptWarning)(void* ui, void*, lua::State* L, const char* message) = nullptr;
void(__fastcall* g_closeLua)(void* ui, void*) = nullptr;

/// Once per frame, where the developers' own script console was.
void __fastcall onRunConsole(void* ui, void* unused)
{
    g_plugin->overlay.hookDrawing();
    g_plugin->host.onFrame(ui);
    bsh::music::update();
    onlinelock::everyPicture(ui);
    g_runConsole(ui, unused);
}

void __fastcall onScriptWarning(void* ui, void* unused, lua::State* L, const char* message)
{
    if (message != nullptr)
        g_plugin->host.onScriptWarning(message);
    g_scriptWarning(ui, unused, L, message);
}

void __fastcall onCloseLua(void* ui, void* unused)
{
    g_plugin->host.onLuaClosing(ui);
    g_closeLua(ui, unused);
}

/// A text file that is built into the plugin (plugin.rc).
std::string_view builtInText(int id)
{
    const HRSRC place = FindResourceW(g_module, MAKEINTRESOURCEW(id), RT_RCDATA);
    const HGLOBAL data = place != nullptr ? LoadResource(g_module, place) : nullptr;
    return data != nullptr ? std::string_view(static_cast<const char*>(LockResource(data)), SizeofResource(g_module, place)) : std::string_view();
}

void start()
{
    wchar_t file[MAX_PATH];
    GetModuleFileNameW(g_module, file, MAX_PATH);
    const std::filesystem::path plugin(file);
    bsh::secondsNow(); // the clock starts here
    bsh::log().open(std::filesystem::path(plugin).replace_extension(L".log"));
    bsh::info("BlurScriptHook {}", BSH_VERSION);

    if (!bsh::isKnownGame())
        return;
    bsh::createSettings(plugin, builtInText(ID_SETTINGS));
    const bsh::Settings settings = bsh::loadSettings(plugin);
    std::error_code ignored;
    std::filesystem::create_directories(settings.scripts, ignored);

    if (MH_Initialize() != MH_OK) {
        bsh::failure("The hook library doesn't start. The plugin stays off.");
        return;
    }
    // Never deleted: the game calls into it until the very end.
    g_plugin = new Plugin(settings, builtInText(ID_PRELUDE), builtInText(ID_NATIVES));
    if (!bsh::hook(blur::address::kRunConsole, &onRunConsole, g_runConsole)) {
        bsh::failure("The game's script system could not be hooked. The plugin stays off.");
        return;
    }
    if (!bsh::hook(blur::address::kScriptWarning, &onScriptWarning, g_scriptWarning))
        bsh::warning("The game's messages about wrong arguments will be missing.");
    bsh::hook(blur::address::kCloseLua, &onCloseLua, g_closeLua);
    g_plugin->overlay.hookKeyboard();
    if (!onlinelock::install([](std::uintptr_t place, auto* detour, auto*& original) { return bsh::hook(place, detour, original); },
                                 [](const std::string& line) { bsh::info("{}", line); }, true))
        bsh::warning("The menu can't say that there is no online play with plugins.");
    bsh::music::start();
    if (settings.remoteConsole)
        bsh::startRemoteConsole(g_plugin->host);
}

void startOnce()
{
    static std::once_flag once;
    std::call_once(once, start);
}

DWORD WINAPI startLater(void*)
{
    startOnce();
    return 0;
}

} // namespace

/// For other plugins: shows a short message on the screen. From any thread.
extern "C" __declspec(dllexport) void __cdecl BlurScriptHookNotify(const char* text, float seconds)
{
    if (g_plugin != nullptr && text != nullptr)
        g_plugin->display.notify(text, std::clamp(seconds, 0.5f, 60.0f));
}

/// For the plugin BlurTriggers: something in the car was clicked that runs a function of a script. See "trigger" at the end of
/// prelude.lua. `complain` hears when that function can't be found. From any thread.
extern "C" __declspec(dllexport) void __cdecl BlurScriptHookTrigger(int car, const char* script, const char* function, const char* part, const char* event, float amount,
                                                                    const char* trigger, void(__cdecl* complain)(const char* text))
{
    if (g_plugin != nullptr)
        g_plugin->host.clicked({car, script, function, part, event, amount, trigger, complain});
}

/// Ultimate ASI Loader calls this right after loading the file.
extern "C" __declspec(dllexport) void InitializeASI() { startOnce(); }

BOOL WINAPI DllMain(HMODULE module, DWORD reason, void*)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        // Nothing big may happen in here. Other loaders only load the file, so a thread starts the
        // plugin if InitializeASI() isn't called.
        if (const HANDLE thread = CreateThread(nullptr, 0, &startLater, nullptr, 0, nullptr))
            CloseHandle(thread);
    }
    return TRUE;
}
