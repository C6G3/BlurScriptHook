#pragma once
// Reading and changing the game's tuning variables by name.
// Only to be used on the thread that runs the game's scripts.

#include "game/TuningVariable.hpp"

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace bsh {

/// A value of any type of tuning variable.
struct TuningValue {
    double number = 0;             ///< Bool, Int, Float, Enum
    std::string text;              ///< Text
    std::array<float, 4> vector{}; ///< Vector2, 3, 4 and Colour

    bool operator==(const TuningValue&) const = default;
};

class Tuning {
public:
    /// All variables, sorted by name.
    const std::vector<blur::TuningVariable*>& all();

    /// Another number whenever the game has created or destroyed variables.
    int revision() { return all(), revision_; }

    /// Upper and lower case are the same. Null when there is none.
    blur::TuningVariable* find(std::string_view name);

    /// Those whose name has every word of `text` in it.
    std::vector<blur::TuningVariable*> search(std::string_view text);

    /// Changes the value and tells the game about it. Throws std::invalid_argument for an
    /// Action, or for an Enum value that isn't one of the choices.
    void set(blur::TuningVariable& variable, const TuningValue& value);

    /// Back to what the game had before the plugin changed it.
    void reset(blur::TuningVariable& variable);
    void resetAll();

    bool changed(const blur::TuningVariable& variable) const { return before_.contains(&variable); }
    std::size_t changedCount() const { return before_.size(); }

    /// The value the game had before the plugin changed it.
    std::string originalText(const blur::TuningVariable& variable) const;

    /// Runs an Action. Throws std::runtime_error when it isn't one or when it crashed.
    void run(blur::TuningVariable& variable);

    /// All that is changed, in the file tuning.json of this folder: { "Game.SlowDownTimeScale": 0.2 }. Both return how many there are.
    int load(const std::filesystem::path& folder);
    int save(const std::filesystem::path& folder);

private:
    void write(blur::TuningVariable& variable, const TuningValue& value);

    std::vector<blur::TuningVariable*> variables_;
    int revision_ = 0;
    std::map<const blur::TuningVariable*, TuningValue> before_;
};

TuningValue currentValue(const blur::TuningVariable& variable);

/// "true", "9.8", "Shunt", "1 0.5 0 1"
std::string describeValue(const blur::TuningVariable& variable, const TuningValue& value);

/// The reverse. Throws std::invalid_argument with an explanation.
TuningValue parseValue(const blur::TuningVariable& variable, std::string_view text);

/// How many numbers a vector or colour has; 0 for the other types.
int vectorSize(blur::TuningType type);

std::string_view typeName(blur::TuningType type);

} // namespace bsh
