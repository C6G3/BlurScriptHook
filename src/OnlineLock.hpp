#pragma once
// No online play while plugins are in the game. Who chooses "online" in the menu gets a box of the game's own, which says how to switch the
// plugins off and on again. Everything else in the menu stays as it is, the local network as well.
//
// Every plugin brings this file along, because each of them can be installed alone; it is the same in all of them. The first one that starts
// puts the lock in, and the others leave it to that one. The lock only stands in front of what a plugin does itself: in an online session
// each of them keeps still, as it always did.

#include <windows.h>

#include <tlhelp32.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace onlinelock {

/// The places in Blur.exe that this needs. The plugin has made sure before that it is the right one.
namespace game {

struct Lua;
using Code = std::array<unsigned char, 8>;

/// Once per picture in the menus (the UI object in ECX), and where that object keeps the Lua of the menus.
inline constexpr std::uintptr_t kEveryPicture = 0x0073C220, kLuaInUi = 0x2790;
inline constexpr Code kCodeOfEveryPicture{0x56, 0x57, 0x8B, 0xF9, 0x80, 0x7F, 0x53, 0x00};
/// The text with a number, in the language of the player (the list of all texts in ECX): UTF-16.
inline constexpr std::uintptr_t kTextOf = 0x0073F8E0;
inline constexpr Code kCodeOfTextOf{0x53, 0x8B, 0x5C, 0x24, 0x08, 0x56, 0x57, 0x8B};

// The Lua 5.1 in the game: https://www.lua.org/manual/5.1/
inline constexpr int kRegistry = -10000;
inline const auto settop = reinterpret_cast<void(__cdecl*)(Lua*, int index)>(0x00AE2520);
inline const auto checkstack = reinterpret_cast<int(__cdecl*)(Lua*, int extra)>(0x00AE23D0);
inline const auto tolstring = reinterpret_cast<const char*(__cdecl*)(Lua*, int index, std::size_t* length)>(0x00AE29B0);
inline const auto pushnumber = reinterpret_cast<void(__cdecl*)(Lua*, double value)>(0x00AE2BA0);
inline const auto pushcclosure = reinterpret_cast<void(__cdecl*)(Lua*, int(__cdecl*)(Lua*), int upvalues)>(0x00AE2CF0);
inline const auto getfield = reinterpret_cast<void(__cdecl*)(Lua*, int index, const char* key)>(0x00AE2E30);
inline const auto setfield = reinterpret_cast<void(__cdecl*)(Lua*, int index, const char* key)>(0x00AE3050);
inline const auto pcall = reinterpret_cast<int(__cdecl*)(Lua*, int arguments, int results, int handler)>(0x00AE3330);
inline const auto loadbuffer = reinterpret_cast<int(__cdecl*)(Lua*, const char* code, std::size_t size, const char* name)>(0x00AE41F0);

/// Another plugin may have stepped in there before: then it begins with a jump of 5 bytes, and the rest is still the game's.
inline bool isAt(std::uintptr_t place, const Code& code)
{
    const auto* found = reinterpret_cast<const unsigned char*>(place);
    const std::size_t from = found[0] == 0xE9 ? 5 : 0;
    return std::memcmp(found + from, code.data() + from, code.size() - from) == 0;
}

} // namespace game

inline constexpr const char* kName = "BlurOnlineLock"; ///< where the function for every picture is kept in Lua
inline constexpr std::uint32_t kTitle = 0x0B1A5E01, kMessage = 0x0B1A5E02; ///< numbers that no text of the game has

/// Whoever chooses "online" makes the menu call net_MpEnter() with that mode, and then the function that connects, or the one that loads the
/// profile when the player is connected already. The game makes such functions anew whenever it loads their file, so this looks for them in
/// every picture.
inline constexpr std::string_view kScript = R"(
local describe, title, message = ...
local kind = 16972
local ours = {}
local is_chosen = false

local function tell()
    describe()
    CustomPopup.Data[kind] = {
        darken = true, title_text_ID = title, message_text_ID = message, no_back = true,
        next_text_ID = CustomPopup.Data[UIEnums.CustomPopups.NoLanGames].next_text_ID,
    }
    SetupCustomPopup(kind)
end

local function replace(name, make)
    local now = rawget(_G, name)
    if now ~= nil and now ~= ours[name] then
        ours[name] = make(now)
        rawset(_G, name, ours[name])
    end
end

local function enter(original)
    return function(mode, ...)
        if mode ~= UIEnums.GameMode.Online then
            return original(mode, ...)
        end
        is_chosen = true
    end
end

local function connect(original)
    return function(...)
        if not is_chosen then
            return original(...)
        end
        is_chosen = false
        tell()
    end
end

return function()
    is_chosen = false
    replace("net_MpEnter", enter)
    replace("net_StartServiceConnection", connect)
    replace("net_StartStorageDownload", connect)
end
)";

/// What the box says. `loaders`: the files that bring the plugins into the game.
inline std::wstring messageFor(const std::vector<std::wstring>& loaders)
{
    std::wstring how;
    for (const std::wstring& name : loaders)
        how += (how.empty() ? L"rename " : L" and ") + name + L" to " + name + L".bak";
    const std::wstring start = L"Online play is not possible while plugins are active. To disable them, close Blur, and ";
    return how.empty() ? start + L"take them out of the folder scripts." : start + how + L". To enable them again, remove .bak.";
}

/// Ultimate ASI Loader can have many names, and there can be more than one. Their names are given as they are in the folder of the game.
inline std::vector<std::wstring> loadersOfPlugins()
{
    std::vector<std::wstring> names;
    const HANDLE modules = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, 0);
    if (modules == INVALID_HANDLE_VALUE)
        return names;
    MODULEENTRY32W module{};
    module.dwSize = sizeof(module);
    for (BOOL more = Module32FirstW(modules, &module); more != FALSE; more = Module32NextW(modules, &module)) {
        if (GetProcAddress(module.hModule, "IsUltimateASILoader") == nullptr)
            continue;
        WIN32_FIND_DATAW file;
        const HANDLE found = FindFirstFileW(module.szExePath, &file);
        names.emplace_back(found != INVALID_HANDLE_VALUE ? file.cFileName : module.szModule);
        if (found != INVALID_HANDLE_VALUE)
            FindClose(found);
    }
    CloseHandle(modules);
    std::ranges::sort(names);
    return names;
}

struct Lock {
    void(__fastcall* everyPicture)(void* ui, void* unused) = nullptr;
    const wchar_t*(__fastcall* textOf)(void* texts, void* unused, std::uint32_t number) = nullptr;
    std::function<void(const std::string&)> say;
    std::wstring message;
    game::Lua* lua = nullptr; ///< the one that has the script
    bool isOn = false; ///< this plugin has it
};

/// Never deleted: the game calls into it until the very end.
inline Lock& lock()
{
    static Lock* const lock = new Lock;
    return *lock;
}

inline int __cdecl describe(game::Lua*)
{
    lock().message = messageFor(loadersOfPlugins());
    lock().say("Online play was chosen. The game tells the player how to switch the plugins off.");
    return 0;
}

/// Calls a function with so many values. After a mistake the lock keeps still, and the menu stays as it is.
inline void call(game::Lua* lua, int arguments, int results)
{
    if (game::pcall(lua, arguments, results, 0) == 0)
        return;
    const char* problem = game::tolstring(lua, -1, nullptr);
    lock().say("The menu can't tell the player about online play: " + std::string(problem != nullptr ? problem : "?"));
    game::settop(lua, -2);
    lock().isOn = false;
}

/// Once per picture in the menus.
inline void everyPicture(void* ui)
{
    game::Lua* const lua = *reinterpret_cast<game::Lua**>(static_cast<char*>(ui) + game::kLuaInUi);
    if (lua == nullptr || !lock().isOn)
        return;
    game::checkstack(lua, 16);
    if (std::exchange(lock().lua, lua) != lua) { // the game has started its scripts, for the first time or again
        game::loadbuffer(lua, kScript.data(), kScript.size(), "=online lock");
        game::pushcclosure(lua, describe, 0);
        game::pushnumber(lua, kTitle);
        game::pushnumber(lua, kMessage);
        call(lua, 3, 1);
        if (!lock().isOn)
            return;
        game::setfield(lua, game::kRegistry, kName);
    }
    game::getfield(lua, game::kRegistry, kName);
    call(lua, 0, 0);
}

inline void __fastcall onEveryPicture(void* ui, void* unused)
{
    everyPicture(ui);
    lock().everyPicture(ui, unused);
}

inline const wchar_t* __fastcall onTextOf(void* texts, void* unused, std::uint32_t number)
{
    if (number == kTitle)
        return L"ASI LOADER DETECTED";
    return number == kMessage ? lock().message.c_str() : lock().textOf(texts, unused, number);
}

/// hook(place, detour, original) puts a function in the place of one of the game's, say(line) writes into the log of the plugin.
/// `callsItself`: the plugin is in kEveryPicture for its own work, and calls everyPicture() from there. Returns whether online play is locked
/// now, by this plugin or by another one.
template <class Hook>
bool install(Hook&& hook, std::function<void(const std::string&)> say, bool callsItself = false)
{
    const HANDLE first = CreateMutexW(nullptr, FALSE, (L"Local\\Online play in Blur " + std::to_wstring(GetCurrentProcessId())).c_str());
    if (first != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(first);
        return true;
    }
    lock().say = std::move(say);
    lock().isOn = game::isAt(game::kEveryPicture, game::kCodeOfEveryPicture) && game::isAt(game::kTextOf, game::kCodeOfTextOf)
        && hook(game::kTextOf, &onTextOf, lock().textOf) && (callsItself || hook(game::kEveryPicture, &onEveryPicture, lock().everyPicture));
    return lock().isOn;
}

} // namespace onlinelock
