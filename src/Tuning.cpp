#include "Tuning.hpp"

#include "Guard.hpp"
#include "Log.hpp"
#include "Text.hpp"
#include "game/Addresses.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace bsh {
namespace {

using blur::TuningType;
using blur::TuningVariable;

double parseNumber(std::string_view text)
{
    double value = 0;
    if (text.starts_with('+'))
        text.remove_prefix(1);
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc() || end != text.data() + text.size() || !std::isfinite(value))
        throw std::invalid_argument(std::format("\"{}\" is not a number", text));
    return value;
}

std::string numberText(double value) { return std::format("{:.7g}", value); }

} // namespace

int vectorSize(TuningType type)
{
    switch (type) {
    case TuningType::Vector2: return 2;
    case TuningType::Vector3: return 3;
    case TuningType::Vector4:
    case TuningType::Colour: return 4;
    default: return 0;
    }
}

std::string_view typeName(TuningType type)
{
    switch (type) {
    case TuningType::Bool: return "true/false";
    case TuningType::Int: return "whole number";
    case TuningType::Float: return "number";
    case TuningType::Enum: return "choice";
    case TuningType::Text: return "text";
    case TuningType::Action: return "command";
    case TuningType::Vector2: return "2 numbers";
    case TuningType::Vector3: return "3 numbers";
    case TuningType::Vector4: return "4 numbers";
    case TuningType::Colour: return "colour";
    default: return "unknown";
    }
}

TuningValue currentValue(const TuningVariable& v)
{
    TuningValue value;
    switch (v.type()) {
    case TuningType::Bool: value.number = v.boolean.value; break;
    case TuningType::Int: value.number = v.integer.value; break;
    case TuningType::Float: value.number = v.real.value; break;
    case TuningType::Enum: value.number = v.choice(); break;
    case TuningType::Text: value.text = v.text.value != nullptr ? v.text.value : ""; break;
    default:
        for (int i = 0; i < vectorSize(v.type()); ++i)
            value.vector[static_cast<std::size_t>(i)] = v.vector[i];
        break;
    }
    return value;
}

std::string describeValue(const TuningVariable& variable, const TuningValue& value)
{
    switch (variable.type()) {
    case TuningType::Bool: return value.number != 0 ? "true" : "false";
    case TuningType::Int:
    case TuningType::Float: return numberText(value.number);
    case TuningType::Enum:
        for (const blur::TuningChoice* choice = variable.choices; choice->name != nullptr; ++choice)
            if (choice->value == static_cast<int>(value.number))
                return choice->name;
        return numberText(value.number);
    case TuningType::Text: return value.text;
    default: {
        std::string text;
        for (int i = 0; i < vectorSize(variable.type()); ++i)
            text += (i > 0 ? " " : "") + numberText(value.vector[static_cast<std::size_t>(i)]);
        return text;
    }
    }
}

TuningValue parseValue(const TuningVariable& variable, std::string_view text)
{
    text = trimmed(text);
    TuningValue value;
    switch (variable.type()) {
    case TuningType::Bool:
        if (compareNoCase(text, "true") == 0 || compareNoCase(text, "on") == 0 || text == "1")
            value.number = 1;
        else if (compareNoCase(text, "false") != 0 && compareNoCase(text, "off") != 0 && text != "0")
            throw std::invalid_argument(std::format("{} is either true or false", variable.name));
        return value;
    case TuningType::Int:
    case TuningType::Float:
        value.number = parseNumber(text);
        return value;
    case TuningType::Enum: {
        std::string choices;
        for (const blur::TuningChoice* choice = variable.choices; choice->name != nullptr; ++choice) {
            if (compareNoCase(choice->name, text) == 0 || std::to_string(choice->value) == text) {
                value.number = choice->value;
                return value;
            }
            choices += (choices.empty() ? "" : ", ") + std::string(choice->name);
        }
        throw std::invalid_argument(std::format("{} can be: {}", variable.name, choices));
    }
    case TuningType::Text:
        value.text = text;
        return value;
    case TuningType::Action:
        throw std::invalid_argument(std::format("{} is a command, not a value: use run", variable.name));
    default: {
        const int size = vectorSize(variable.type());
        for (int i = 0; i < size; ++i) {
            text = trimmed(text);
            const std::size_t end = std::min(text.find_first_of(" ,\t"), text.size());
            if (end == 0)
                throw std::invalid_argument(std::format("{} needs {} numbers", variable.name, size));
            value.vector[static_cast<std::size_t>(i)] = static_cast<float>(parseNumber(text.substr(0, end)));
            text.remove_prefix(std::min(end + 1, text.size()));
        }
        return value;
    }
    }
}

const std::vector<TuningVariable*>& Tuning::all()
{
    // The game raises this flag whenever a variable is created or destroyed.
    bool& listChanged = *reinterpret_cast<bool*>(blur::address::kTuningListChanged);
    if (variables_.empty() || listChanged) {
        listChanged = false;
        ++revision_;
        variables_.clear();
        for (TuningVariable* v = blur::firstTuningVariable(); v != nullptr; v = blur::nextTuningVariable(v))
            variables_.push_back(v);
        std::ranges::stable_sort(variables_, [](const auto* a, const auto* b) { return compareNoCase(a->name, b->name) < 0; });
        // Forget variables that no longer exist.
        std::erase_if(before_, [this](const auto& entry) { return std::ranges::find(variables_, entry.first) == variables_.end(); });
    }
    return variables_;
}

TuningVariable* Tuning::find(std::string_view name)
{
    const auto& variables = all();
    const auto found = std::lower_bound(variables.begin(), variables.end(), name, [](const TuningVariable* v, std::string_view wanted) {
        return compareNoCase(v->name, wanted) < 0;
    });
    return found != variables.end() && compareNoCase((*found)->name, name) == 0 ? *found : nullptr;
}

std::vector<TuningVariable*> Tuning::search(std::string_view text)
{
    std::vector<TuningVariable*> found;
    std::ranges::copy_if(all(), std::back_inserter(found), [text](const TuningVariable* v) { return hasWords(v->name, text); });
    return found;
}

void Tuning::set(TuningVariable& variable, const TuningValue& value)
{
    if (variable.type() == TuningType::Action)
        throw std::invalid_argument(std::format("{} is a command, not a value: use run", variable.name));
    if (variable.type() == TuningType::Enum) {
        const blur::TuningChoice* choice = variable.choices;
        while (choice->name != nullptr && choice->value != static_cast<int>(value.number))
            ++choice;
        if (choice->name == nullptr)
            throw std::invalid_argument(std::format("{} has no choice {}", variable.name, value.number));
    }
    const TuningValue old = currentValue(variable);
    if (old == value)
        return;
    // Remember the game's own value the first time; forget it when it is back.
    const auto entry = before_.try_emplace(&variable, old).first;
    write(variable, value);
    if (entry->second == currentValue(variable))
        before_.erase(entry);
}

void Tuning::reset(TuningVariable& variable)
{
    if (const auto entry = before_.find(&variable); entry != before_.end()) {
        const TuningValue value = entry->second;
        before_.erase(entry);
        write(variable, value);
    }
}

/// Without any checks: the game's own value may be something that can't be chosen ("none yet").
void Tuning::write(TuningVariable& variable, const TuningValue& value)
{
    switch (variable.type()) {
    case TuningType::Bool: variable.boolean.value = value.number != 0; break;
    case TuningType::Int: variable.integer.value = static_cast<int>(std::lround(value.number)); break;
    case TuningType::Float: variable.real.value = static_cast<float>(value.number); break;
    case TuningType::Enum: variable.setChoice(static_cast<int>(value.number)); break;
    case TuningType::Text: // the game's own function: it copies the text into the game's memory
        reinterpret_cast<void(__thiscall*)(TuningVariable*, const char*)>(blur::address::kSetTuningText)(&variable, value.text.c_str());
        break;
    default:
        for (int i = 0; i < vectorSize(variable.type()); ++i)
            variable.vector[i] = value.vector[static_cast<std::size_t>(i)];
        break;
    }
    variable.flags |= TuningVariable::kChanged;
    blur::tuningChangedFlag() = true;
    if (variable.onChange != nullptr) {
        auto notify = [&variable] { variable.onChange(&variable, variable.onChangeArgument); };
        if (Crash crash; !runGuarded(notify, crash))
            warning("{}: the game's reaction to the change crashed ({})", variable.name, crash.describe());
    }
}

void Tuning::resetAll()
{
    all(); // drops variables that no longer exist
    while (!before_.empty())
        reset(const_cast<TuningVariable&>(*before_.begin()->first));
}

std::string Tuning::originalText(const TuningVariable& variable) const
{
    const auto entry = before_.find(&variable);
    return describeValue(variable, entry != before_.end() ? entry->second : currentValue(variable));
}

void Tuning::run(TuningVariable& variable)
{
    if (variable.type() != TuningType::Action)
        throw std::runtime_error(std::format("{} is a value, not a command", variable.name));
    auto action = [&variable] { variable.action.function(variable.action.argument); };
    if (Crash crash; !runGuarded(action, crash))
        throw std::runtime_error(std::format("{} crashed ({}). It probably needs a running race.", variable.name, crash.describe()));
}

int Tuning::load(const std::filesystem::path& file)
{
    std::ifstream in(file);
    int count = 0;
    int lineNumber = 0;
    for (std::string line; std::getline(in, line);) {
        ++lineNumber;
        const std::string_view text = trimmed(std::string_view(line).substr(0, line.find(';')));
        if (text.empty())
            continue;
        try {
            const std::size_t equals = text.find('=');
            if (equals == std::string_view::npos)
                throw std::invalid_argument("expected: name = value");
            const std::string_view name = trimmed(text.substr(0, equals));
            TuningVariable* variable = find(name);
            if (variable == nullptr)
                throw std::invalid_argument(std::format("the game has no variable \"{}\"", name));
            set(*variable, parseValue(*variable, text.substr(equals + 1)));
            ++count;
        } catch (const std::exception& error) {
            warning("{}, line {}: {}", file.filename().string(), lineNumber, error.what());
        }
    }
    return count;
}

int Tuning::save(const std::filesystem::path& file)
{
    all();
    std::ofstream out(file, std::ios::trunc);
    if (!out)
        throw std::runtime_error("cannot write " + file.string());
    out << "; Tuning variables that BlurScriptHook sets when the game starts. One per line: name = value\n"
           "; The game's own value stands behind each. Delete a line, or this file, to go back to normal.\n";
    std::vector<const TuningVariable*> names;
    for (const auto& [variable, value] : before_)
        names.push_back(variable);
    std::ranges::sort(names, [](const auto* a, const auto* b) { return compareNoCase(a->name, b->name) < 0; });
    for (const TuningVariable* variable : names)
        out << std::format("{} = {} ; {}\n", variable->name, describeValue(*variable, currentValue(*variable)),
                           describeValue(*variable, before_.at(variable)));
    return static_cast<int>(names.size());
}

} // namespace bsh
