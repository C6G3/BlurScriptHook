#pragma once
// The files that scripts can use. The plugin BlurAddOns has all of them in one tree (BlurFiles.hpp): the folder of the player's scripts is its part
// "lua", and every add-on is in there. Without BlurAddOns, or with one before 0.17, there is no such tree. Then there are the player's own scripts,
// and those that the car he drives brings along.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace bsh {

class ScriptFiles {
public:
    /// `folder` is the one with the player's scripts.
    explicit ScriptFiles(std::filesystem::path folder) : folder_(std::move(folder)) {}

    /// Puts the player's folder into the tree. Not before all plugins are there.
    void mount() const;
    bool hasTree() const;

    struct Found {
        std::string place; ///< in the tree: "lua\\roadster\\roof.lua"
        std::string addOn; ///< whose it is: "roadster". Empty: the player's own
    };
    /// The file of this kind ("lua", "animations"...; empty: any) that a script means by a name. `own`: the place of that script, and then what lies beside
    /// it comes first; or an add-on, as ofCar() calls it. Empty: none of them.
    std::optional<Found> find(const std::string& own, const std::string& kind, const std::string& name) const;

    /// Throws std::runtime_error when it is too long for a script.
    std::optional<std::string> read(const std::string& place) const;

    /// The places of all files in a folder of the tree, and in the folders in it.
    std::vector<std::string> list(const std::string& folder) const;

    /// The scripts that nobody has to ask for: those right in the folder "lua" of an add-on, or right in the player's own folder (empty). By name.
    std::vector<Found> thatStart(const std::string& addOn) const;

    /// What the add-on that brings this car is called. Nothing when none does.
    std::optional<std::string> ofCar(int car) const;
    /// The cars that an add-on brings.
    std::vector<int> carsOf(const std::string& addOn) const;

private:
    std::filesystem::path folder_;
};

} // namespace bsh
