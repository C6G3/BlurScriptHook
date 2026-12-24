// BlurScriptHook.asi: a plugin for Blur (2010, PC) that runs commands and Lua scripts inside the
// game. An .asi file is an ordinary DLL; the ASI loader (dinput8.dll) loads it into the game and
// calls InitializeASI().

#include "AddOns.hpp"
#include "Display.hpp"
#include "GameCheck.hpp"
#include "Guard.hpp"
#include "Log.hpp"
#include "NativeList.hpp"
#include "Overlay.hpp"
#include "RemoteConsole.hpp"
#include "ScriptHost.hpp"
#include "Settings.hpp"
#include "game/Addresses.hpp"
#include "resource.h"
#include "version.h"

#include <windows.h>

#include <MinHook.h>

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

    Plugin(const bsh::Settings& chosen, const bsh::BuiltInScripts& scripts, std::string_view nativeList)
        : settings(chosen), natives(nativeList), host(settings, scripts, natives, display), overlay(host, natives, display)
    {
    }
};
Plugin* g_plugin = nullptr;

// The game's functions that the plugin steps into. They belong to C++ objects ("this" is in
// ECX); __fastcall with an unused second argument is how a plain function takes their place.
void(__fastcall* g_runConsole)(void* ui, void*) = nullptr;
void(__fastcall* g_scriptWarning)(void* ui, void*, lua::State* L, const char* message) = nullptr;
void(__fastcall* g_closeLua)(void* ui, void*) = nullptr;
int(__fastcall* g_loadDataFiles)(void* files, void*) = nullptr;
bool(__fastcall* g_readBankLists)(void* lists, void*, const void* folder) = nullptr;

/// Once per frame, where the developers' own script console was.
void __fastcall onRunConsole(void* ui, void* unused)
{
    bsh::updateMenus();
    g_plugin->host.onFrame(ui);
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

int __fastcall onLoadDataFiles(void* files, void* unused)
{
    const int result = g_loadDataFiles(files, unused);
    for (const std::filesystem::path& folder : g_plugin->settings.addOns)
        bsh::loadAddOns(folder);
    return result;
}

bool __fastcall onReadBankLists(void* lists, void* unused, const void* folder)
{
    const bool result = g_readBankLists(lists, unused, folder);
    bsh::addBankLists(lists);
    return result;
}

template <class Function>
bool hook(std::uintptr_t address, Function* detour, Function*& original)
{
    void* target = reinterpret_cast<void*>(address);
    return MH_CreateHook(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original)) == MH_OK &&
           MH_EnableHook(target) == MH_OK;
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
    const bsh::Settings settings = bsh::loadSettings(plugin);
    std::error_code ignored;
    std::filesystem::create_directories(settings.scripts, ignored);

    if (MH_Initialize() != MH_OK) {
        bsh::failure("The hook library doesn't start. The plugin stays off.");
        return;
    }
    // Never deleted: the game calls into it until the very end.
    g_plugin = new Plugin(settings, {.prelude = builtInText(ID_PRELUDE), .addOnCars = builtInText(ID_ADDON_CARS)}, builtInText(ID_NATIVES));
    if (!hook(blur::address::kRunConsole, &onRunConsole, g_runConsole)) {
        bsh::failure("The game's script system could not be hooked. The plugin stays off.");
        return;
    }
    if (!hook(blur::address::kScriptWarning, &onScriptWarning, g_scriptWarning))
        bsh::warning("The game's messages about wrong arguments will be missing.");
    hook(blur::address::kCloseLua, &onCloseLua, g_closeLua);
    if (!hook(blur::address::kLoadDataFiles, &onLoadDataFiles, g_loadDataFiles))
        bsh::warning("The game's data files could not be hooked: add-ons will be missing.");
    if (!hook(blur::address::kReadBankLists, &onReadBankLists, g_readBankLists))
        bsh::warning("The game's list of sound banks could not be hooked: add-ons will be silent.");
    g_plugin->overlay.install();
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
