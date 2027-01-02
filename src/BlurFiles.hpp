#pragma once
// Files that plugins, scripts and add-ons of Blur (2010, PC) share. Copy this file into your own plugin; it needs nothing else.
//
// BlurAddOns puts all of them into one tree. It is only there in memory: nothing is unpacked, and nothing is copied. What kind of file it is comes
// first, then the add-on:
//
//     lua\roof.lua                     the player's own one, out of scripts\BlurScriptHook
//     lua\roadster\roof.lua            lua\roof.lua in the add-on roadster, whether that is a folder or roadster.pak
//     animations\roadster\roof.cycle   animations\roof.cycle in there
//     audio\doors\metal\open.wav       audio\metal\open.wav in the add-on doors, which has nothing but sounds
//     addons\roadster\roadster.bin     every other file, too: below "addons" each add-on is as it is, with all its folders
//
// For example:
//
//     #include "BlurFiles.hpp"
//
//     blurfiles::mount("mykind", pluginFolder / "things");            // your own folder: from now on everybody finds it there
//     for (const std::string& place : blurfiles::list("mykind"))      // your files, and those of every add-on with a folder "mykind"
//         if (const auto content = blurfiles::read(place))
//             use(*content);
//
// Without BlurAddOns 0.17 or newer there is no tree: list() is empty, and the others say so. It is the same in an online session, until that is over; in
// a local network everything works. BlurAddOns reads the add-ons before the game shows its first screen, so ask then or later. All of this works from
// any thread. Names are in the encoding of Windows.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace blurfiles {
namespace detail {

template <class Function>
Function* functionOf(const char* name)
{
    const HMODULE plugin = GetModuleHandleW(L"BlurAddOns.asi");
    return plugin != nullptr ? reinterpret_cast<Function*>(GetProcAddress(plugin, name)) : nullptr;
}

/// Calls `ask(buffer, room)` for the length first, and then for the content.
template <class Content, class Ask>
std::optional<Content> answerTo(Ask ask)
{
    const int length = ask(nullptr, 0);
    if (length < 0)
        return std::nullopt;
    Content content(static_cast<std::size_t>(length), typename Content::value_type());
    if (length > 0 && ask(content.data(), length) != length) // it has changed meanwhile
        return std::nullopt;
    return content;
}

} // namespace detail

/// Whether there is such a tree.
inline bool isThere() { return detail::functionOf<int __cdecl(const char*, char*, int)>("BlurFilesRead") != nullptr; }

/// What the add-on that brings this car is called in the tree: "roadster".
inline std::optional<std::string> ofCar(int car)
{
    const auto ask = detail::functionOf<int __cdecl(int, char*, int)>("BlurFilesOfCar");
    return ask != nullptr ? detail::answerTo<std::string>([&](char* buffer, int room) { return ask(car, buffer, room); }) : std::nullopt;
}

/// The numbers of the cars that an add-on brings, by its name in the tree. Empty when it brings none, or when there is no such add-on.
inline std::vector<int> carsOf(const std::string& addOn)
{
    const auto ask = detail::functionOf<int __cdecl(const char*, int*, int)>("BlurFilesCars");
    const int count = ask != nullptr ? ask(addOn.c_str(), nullptr, 0) : 0;
    std::vector<int> cars(static_cast<std::size_t>(count > 0 ? count : 0));
    if (!cars.empty() && ask(addOn.c_str(), cars.data(), count) != count)
        cars.clear();
    return cars;
}

/// The name of the add-on that the file at a place belongs to. Empty for a file of the base, and nothing when there is no such file.
inline std::optional<std::string> owner(const std::string& place)
{
    const auto ask = detail::functionOf<int __cdecl(const char*, char*, int)>("BlurFilesOwner");
    return ask != nullptr ? detail::answerTo<std::string>([&](char* buffer, int room) { return ask(place.c_str(), buffer, room); }) : std::nullopt;
}

/// The place of a file of this kind. `kind` "lua" and `name` "roof.lua" give "lua\roadster\roof.lua" when `own` is "roadster" and has it, or else
/// "lua\roof.lua". `own` can also be the place of the file that asks, "lua\roadster\doors\left.lua": then what lies beside that one comes first.
/// Names with an add-on in front, "roadster/roof.lua", and whole places, "lua/roadster/roof.lua", work as well. With a / in front of it a name only counts
/// from the top of the tree, whatever the own add-on has.
/// With an empty `kind` it can be any file: "roadster/roadster.bin" gives "addons\roadster\roadster.bin". A file has one place only, however it was asked for.
inline std::optional<std::string> find(const std::string& kind, const std::string& name, const std::string& own = "")
{
    const auto ask = detail::functionOf<int __cdecl(const char*, const char*, const char*, char*, int)>("BlurFilesFind");
    return ask != nullptr ? detail::answerTo<std::string>([&](char* buffer, int room) { return ask(own.c_str(), kind.c_str(), name.c_str(), buffer, room); })
                          : std::nullopt;
}

/// The file at a place. "addons/" in front can be left out: read("roadster/roadster.bin").
inline std::optional<std::vector<char>> read(const std::string& place)
{
    const auto ask = detail::functionOf<int __cdecl(const char*, char*, int)>("BlurFilesRead");
    return ask != nullptr ? detail::answerTo<std::vector<char>>([&](char* buffer, int room) { return ask(place.c_str(), buffer, room); }) : std::nullopt;
}

/// How long the file at a place is, in bytes.
inline std::optional<int> size(const std::string& place)
{
    const auto ask = detail::functionOf<int __cdecl(const char*, char*, int)>("BlurFilesRead");
    const int length = ask != nullptr ? ask(place.c_str(), nullptr, 0) : -1;
    return length >= 0 ? std::optional(length) : std::nullopt;
}

/// The places of all files in a folder of the tree and in the folders in it: "animations", "animations/roadster", or "addons/roadster" for all that is
/// in an add-on. "" gives everything there is.
inline std::vector<std::string> list(const std::string& folder)
{
    const auto ask = detail::functionOf<int __cdecl(const char*, char*, int)>("BlurFilesList");
    const std::string all = ask != nullptr ? detail::answerTo<std::string>([&](char* buffer, int room) { return ask(folder.c_str(), buffer, room); }).value_or("") : "";
    std::vector<std::string> places;
    for (std::size_t from = 0, to = 0; (to = all.find('\n', from)) != std::string::npos; from = to + 1)
        places.push_back(all.substr(from, to - from));
    return places;
}

/// Puts a folder on the disk into the tree at `where`, "lua" or "lua/my plugin". Everybody finds its files there from then on.
inline bool mount(const std::string& where, const std::filesystem::path& folder)
{
    const auto ask = detail::functionOf<int __cdecl(const char*, const wchar_t*)>("BlurFilesMount");
    return ask != nullptr && ask(where.c_str(), folder.c_str()) != 0;
}

} // namespace blurfiles
