#include "GameUi.hpp"

#include <cstddef>

namespace rig {
namespace {

// Addresses in Blur.exe, found in C_UiManager::C_UiManager() at 0x00C3B160.
constexpr std::uintptr_t kGameMalloc = 0x0042C810;
constexpr std::uintptr_t kUiConstructor = 0x0073C140;
constexpr std::uintptr_t kUiStartScripts = 0x0073DE60;
constexpr std::uintptr_t kUiRunConsole = 0x0073C220;
constexpr std::uintptr_t kUiPointer = 0x0115EBA4;
constexpr std::uintptr_t kUiLuaState = 0x2790;

// Adds the groups of UIEnums that come from the game's C++ code (SoundEffect, GameMessage...).
constexpr std::uintptr_t kAddEnums = 0x00C32570;
constexpr std::uintptr_t kScriptBundle = 0x00F9FEF1;
constexpr std::size_t kUiSize = 0x2798;

// The object whose virtual function 3 puts all native functions into the Lua state.
constexpr std::uintptr_t kScriptBinderPointer = 0x01242B68;
constexpr std::uintptr_t kScriptBinderVirtualTable = 0x00EE9998;

} // namespace

void* createGameUi()
{
    static std::uintptr_t scriptBinder[64] = {kScriptBinderVirtualTable};
    *reinterpret_cast<void**>(kScriptBinderPointer) = scriptBinder;

    void* memory = reinterpret_cast<void*(__cdecl*)(std::size_t)>(kGameMalloc)(kUiSize);
    void* ui = reinterpret_cast<void*(__thiscall*)(void*)>(kUiConstructor)(memory);
    *reinterpret_cast<void**>(kUiPointer) = ui;
    reinterpret_cast<void(__thiscall*)(void*, int, const char*, void*)>(kUiStartScripts)(
        ui, 1, "DontShip\\Ui\\Scripts\\", reinterpret_cast<void*>(kScriptBundle));

    static char uiManager[0x400] = {};
    void* luaState = *reinterpret_cast<void**>(static_cast<char*>(ui) + kUiLuaState);
    reinterpret_cast<void(__thiscall*)(void*, void*)>(kAddEnums)(uiManager, luaState);
    reinterpret_cast<void(__cdecl*)(void*, int)>(0x00AE2520)(luaState, 0); // lua_settop
    return ui;
}

void runUiFrame(void* ui)
{
    reinterpret_cast<void(__thiscall*)(void*)>(kUiRunConsole)(ui);
}

} // namespace rig
