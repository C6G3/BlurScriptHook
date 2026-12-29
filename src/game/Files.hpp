#pragma once
// Reads the game's own files, wherever they are: in its archives (cache\*.pak), in those of a mod, or beside Blur.exe.

#include "game/Addresses.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace blur {

/// The content of one, for example "Ui\\Data\\ipf\\MiniMap\\USA_LA_LongBeachDocks_game.ipf". Nothing when there is none of this name.
inline std::optional<std::string> contentOf(std::string_view name)
{
    struct Path {
        bool isAsWritten = true; ///< the game still has to make small letters of capitals
        char text[260] = {};
    } path;
    if (name.size() >= sizeof(path.text))
        return std::nullopt;
    name.copy(path.text, name.size());

    struct Way { ///< to open it: as the game does with all files of the menus
        int thread = -1, order = 0;
        bool a = true, b = true, isOtherWayRound = false; ///< numbers as on the Xbox 360
    } const way;
    // Both of these are objects of the game: at their beginning is the address of a table of functions, and they are called through that.
    using Table = void* const*;
    auto* const files = *reinterpret_cast<const Table* const*>(address::kFiles);
    if (files == nullptr)
        return std::nullopt;
    constexpr std::size_t kOpen = 0, kIsThere = 2, kDelete = 0, kSize = 10;
    constexpr int kToRead = 1;
    if (!reinterpret_cast<bool(__thiscall*)(const Table*, const Path*)>((*files)[kIsThere])(files, &path))
        return std::nullopt;
    auto* const file = reinterpret_cast<const Table*(__thiscall*)(const Table*, const Path*, int, const Way*)>((*files)[kOpen])(files, &path, kToRead, &way);
    if (file == nullptr)
        return std::nullopt;
    std::string content;
    content.resize(reinterpret_cast<std::uint32_t(__thiscall*)(const Table*)>((*file)[kSize])(file));
    const bool isWhole = reinterpret_cast<bool(__thiscall*)(const Table*, char*, std::uint32_t)>(address::kReadFile)(file, content.data(), static_cast<std::uint32_t>(content.size()));
    reinterpret_cast<void*(__thiscall*)(const Table*, int)>((*file)[kDelete])(file, 1);
    return isWhole ? std::optional(std::move(content)) : std::nullopt;
}

} // namespace blur
