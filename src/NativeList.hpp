#pragma once
// What is known about the game's native functions, built into the plugin
// (made by tools/make_natives.py; the full reference is natives/index.html).

#include <string>
#include <string_view>
#include <vector>

namespace bsh {

struct NativeInfo {
    std::string_view line;      ///< all of the following in one text, for searching
    std::string_view name;      ///< "Amax.LoadCar"
    std::string_view arguments; ///< "amax_id, [bool]", in the game's own words where it has some
    std::string_view returns;   ///< "number, boolean"; empty for none
    std::string_view tags;      ///< empty, online, console, save, race
    std::string_view what;      ///< what it does
    std::string_view use;       ///< what it is good for; can be empty
    std::vector<std::string_view> examples; ///< how the game's own scripts call it

    bool has(std::string_view tag) const { return tags.find(tag) != std::string_view::npos; }
};

struct TuningNote {
    std::string_view line;
    std::string_view name;
    std::string_view flags; ///< unused, save
    std::string_view what;
    std::string_view use;

    bool has(std::string_view flag) const { return flags.find(flag) != std::string_view::npos; }
};

class NativeList {
public:
    /// `text` has to stay alive: the list points into it.
    explicit NativeList(std::string_view text);

    const std::vector<NativeInfo>& all() const { return natives_; }
    const NativeInfo* find(std::string_view name) const;

    /// Those with every word in their name, then those whose description has them.
    std::vector<const NativeInfo*> search(std::string_view words) const;

    const TuningNote* tuningNote(std::string_view name) const;

    /// The native whose name looks most like this one; empty when none comes close.
    std::string_view suggestion(std::string_view name) const;

    /// "Amax", "GameData"...
    std::vector<std::string> libraries() const;

private:
    std::vector<NativeInfo> natives_;
    std::vector<TuningNote> tuning_;
};

} // namespace bsh
