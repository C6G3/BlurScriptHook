#include "ScriptFiles.hpp"

#include "BlurFiles.hpp"
#include "Text.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace bsh {
namespace {

constexpr std::string_view kScripts = "lua\\";
constexpr std::uintmax_t kMost = 4 << 20; ///< bytes: a text of 4 MB is a very long one, and the game's Lua has to hold it

/// Whether it begins like this. Upper and lower case are the same.
bool begins(std::string_view text, std::string_view beginning)
{
    return text.size() >= beginning.size() && compareNoCase(text.substr(0, beginning.size()), beginning) == 0;
}

std::optional<std::string> contentOf(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return stream ? std::optional(std::string(std::istreambuf_iterator<char>(stream), {})) : std::nullopt;
}

// Without the tree: what a BlurAddOns before 0.17 says about the car the player drives. Here such an add-on is called by the number of its car, "#7", and
// the file roof.lua in its folder "lua" is at "#7\\lua\\roof.lua".

/// Both functions give as much as there is room for, and return how long all of it is, or -1.
std::optional<std::string> askOld(const char* function, int car, const std::string& what)
{
    const auto give = blurfiles::detail::functionOf<int __cdecl(int, const char*, char*, int)>(function);
    return give != nullptr ? blurfiles::detail::answerTo<std::string>([&](char* buffer, int room) { return give(car, what.c_str(), buffer, room); }) : std::nullopt;
}

/// "#7\\lua\\roof.lua" is lua\\roof.lua of car 7.
std::optional<std::pair<int, std::string>> oldPlace(std::string_view place)
{
    int car = 0;
    if (!place.starts_with('#'))
        return std::nullopt;
    const auto [end, error] = std::from_chars(place.data() + 1, place.data() + place.size(), car);
    const std::size_t length = static_cast<std::size_t>(end - place.data());
    return error == std::errc() ? std::optional(std::pair(car, std::string(place.substr(std::min(length + 1, place.size()))))) : std::nullopt;
}

} // namespace

void ScriptFiles::mount() const { blurfiles::mount("lua", folder_); }

bool ScriptFiles::hasTree() const { return blurfiles::isThere(); }

std::optional<ScriptFiles::Found> ScriptFiles::find(const std::string& own, const std::string& kind, const std::string& name) const
{
    if (hasTree()) {
        std::optional<std::string> place = blurfiles::find(kind, name, own);
        std::optional<std::string> owner = place ? blurfiles::owner(*place) : std::nullopt;
        return owner ? std::optional(Found{std::move(*place), std::move(*owner)}) : std::nullopt;
    }
    std::string file(trimmed(name));
    std::ranges::replace(file, '/', '\\');
    if (file.empty() || file.starts_with('\\') || file.find("..") != std::string::npos || file.find(':') != std::string::npos
        || (!kind.empty() && compareNoCase(kind, "lua") != 0))
        return std::nullopt;
    const std::string scripts = kind.empty() ? "" : std::string(kScripts);
    std::string addOn;
    std::vector<std::string> places{own.substr(0, own.rfind('\\') + 1) + file}; // beside the script that asks
    if (const auto old = oldPlace(own)) {
        addOn = std::format("#{}", old->first);
        places.push_back(addOn + "\\" + scripts + file);
        places.push_back(addOn + "\\" + file);
    }
    places.push_back(scripts + file);
    for (const std::string& place : places)
        if (read(place))
            return Found{place, oldPlace(place) ? addOn : ""};
    return std::nullopt;
}

std::optional<std::string> ScriptFiles::read(const std::string& place) const
{
    if (hasTree()) {
        const std::optional<int> size = blurfiles::size(place);
        if (size && static_cast<std::uintmax_t>(*size) > kMost)
            throw std::runtime_error(std::format("{} has {} MB. A script can read files of up to {} MB", place, *size >> 20, kMost >> 20));
        const std::optional<std::vector<char>> content = blurfiles::read(place);
        return content ? std::optional(std::string(content->begin(), content->end())) : std::nullopt;
    }
    if (const auto old = oldPlace(place))
        return askOld("BlurAddOnsRead", old->first, old->second);
    return begins(place, kScripts) ? contentOf(folder_ / place.substr(kScripts.size())) : std::nullopt;
}

std::vector<std::string> ScriptFiles::list(const std::string& folder) const
{
    if (hasTree())
        return blurfiles::list(folder);
    std::vector<std::string> places;
    std::error_code ignored;
    for (std::filesystem::recursive_directory_iterator entry(folder_, ignored), end; entry != end; entry.increment(ignored))
        if (entry->path().filename().string().starts_with('_'))
            entry.disable_recursion_pending();
        else if (entry->is_regular_file(ignored))
            places.push_back(std::string(kScripts) + entry->path().lexically_relative(folder_).string());
    std::erase_if(places, [&](const std::string& place) { return !begins(place, folder + "\\"); });
    std::ranges::sort(places);
    return places;
}

std::vector<ScriptFiles::Found> ScriptFiles::thatStart(const std::string& addOn) const
{
    std::vector<Found> found;
    std::error_code ignored;
    const auto isScript = [](std::string_view name) { return name.size() > 4 && !name.starts_with('_') && compareNoCase(name.substr(name.size() - 4), ".lua") == 0; };
    if (addOn.empty()) {
        for (const auto& entry : std::filesystem::directory_iterator(folder_, ignored))
            if (const std::string name = entry.path().filename().string(); entry.is_regular_file(ignored) && isScript(name))
                found.push_back({std::string(kScripts) + name, ""});
    } else if (const auto old = oldPlace(addOn)) {
        std::string names = askOld("BlurAddOnsList", old->first, "lua").value_or("");
        for (std::size_t from = 0, to = 0; (to = names.find('\n', from)) != std::string::npos; from = to + 1)
            if (const std::string name = names.substr(from, to - from); isScript(name))
                found.push_back({addOn + "\\" + std::string(kScripts) + name, addOn});
    } else {
        const std::string folder = std::string(kScripts) + addOn + "\\";
        for (const std::string& place : blurfiles::list(folder))
            if (begins(place, folder) && place.find('\\', folder.size()) == std::string::npos && isScript(std::string_view(place).substr(folder.size()))
                && blurfiles::owner(place) == addOn) // (and not a folder of the player's that is called like it)
                found.push_back({place, addOn});
    }
    std::ranges::sort(found, [](const Found& a, const Found& b) { return compareNoCase(a.place, b.place) < 0; });
    return found;
}

std::vector<int> ScriptFiles::carsOf(const std::string& addOn) const
{
    const auto old = oldPlace(addOn);
    return old ? std::vector{old->first} : blurfiles::carsOf(addOn);
}

std::optional<std::string> ScriptFiles::ofCar(int car) const
{
    if (hasTree())
        return blurfiles::ofCar(car);
    return askOld("BlurAddOnsList", car, "lua") ? std::optional("#" + std::to_string(car)) : std::nullopt;
}

} // namespace bsh
