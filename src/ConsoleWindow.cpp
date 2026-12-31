#include "ConsoleWindow.hpp"

#include "Text.hpp"
#include "version.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <format>
#include <stdexcept>

namespace bsh {
namespace {

constexpr ImVec4 kAccent(1.00f, 0.45f, 0.10f, 1.0f); // Blur's orange
constexpr ImVec4 kQuiet(0.58f, 0.62f, 0.68f, 1.0f);
constexpr ImVec4 kGood(0.55f, 0.90f, 0.60f, 1.0f);
constexpr ImVec4 kWarning(1.00f, 0.80f, 0.35f, 1.0f);
constexpr ImVec4 kError(1.00f, 0.45f, 0.42f, 1.0f);
constexpr ImVec4 kInput(0.45f, 0.78f, 1.00f, 1.0f);

ImVec4 colourOf(Level level)
{
    switch (level) {
    case Level::Input: return kInput;
    case Level::Result: return kGood;
    case Level::Warning: return kWarning;
    case Level::Error: return kError;
    default: return ImVec4(0.90f, 0.91f, 0.93f, 1.0f);
    }
}

void text(std::string_view value) { ImGui::TextUnformatted(value.data(), value.data() + value.size()); }

void coloured(const ImVec4& colour, std::string_view value)
{
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    text(value);
    ImGui::PopStyleColor();
}

void wrapped(std::string_view value)
{
    ImGui::PushTextWrapPos(0.0f);
    text(value);
    ImGui::PopTextWrapPos();
}

/// Beside the mouse: what a tuning variable is.
void explain(const TuningNote& note)
{
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
    text(note.what);
    if (!note.use.empty())
        text(std::format("Use: {}", note.use));
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

} // namespace

void ConsoleWindow::applyStyle(float scale)
{
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6;
    style.FrameRounding = 4;
    style.PopupRounding = 4;
    style.TabRounding = 4;
    style.ScrollbarRounding = 4;
    style.WindowPadding = ImVec2(12, 10);
    style.FramePadding = ImVec2(8, 5);
    style.ItemSpacing = ImVec2(8, 6);
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.065f, 0.085f, 0.95f);
    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.22f);
    style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.16f, 0.09f, 0.05f, 1.0f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.14f, 0.16f, 0.20f, 1.0f);
    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.23f, 0.29f, 1.0f);
    style.Colors[ImGuiCol_Button] = ImVec4(0.22f, 0.25f, 0.31f, 1.0f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.62f, 0.30f, 0.10f, 1.0f);
    style.Colors[ImGuiCol_ButtonActive] = kAccent;
    style.Colors[ImGuiCol_CheckMark] = kAccent;
    style.Colors[ImGuiCol_SliderGrab] = kAccent;
    style.Colors[ImGuiCol_Header] = ImVec4(0.40f, 0.21f, 0.09f, 1.0f);
    style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.30f, 0.19f, 0.12f, 1.0f);
    style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.55f, 0.28f, 0.11f, 1.0f);
    style.Colors[ImGuiCol_Tab] = ImVec4(0.13f, 0.15f, 0.19f, 1.0f);
    style.Colors[ImGuiCol_TabHovered] = ImVec4(0.62f, 0.30f, 0.10f, 1.0f);
    style.Colors[ImGuiCol_TabSelected] = ImVec4(0.45f, 0.23f, 0.09f, 1.0f);
    style.ScaleAllSizes(scale);
}

void ConsoleWindow::toggle()
{
    open_ = !open_;
    justOpened_ = open_;
}

void ConsoleWindow::propose(std::string proposal)
{
    std::snprintf(input_, sizeof(input_), "%s", proposal.c_str());
    showConsole_ = true;
    justOpened_ = true;
}

void ConsoleWindow::draw(float scale)
{
    if (!open_)
        return;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(screen.x * 0.06f, screen.y * 0.14f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(std::max(screen.x * 0.72f, 560 * scale), std::max(screen.y * 0.72f, 380 * scale)), ImGuiCond_FirstUseEver);
    bool keepOpen = true;
    if (ImGui::Begin("BlurScriptHook " BSH_VERSION, &keepOpen, ImGuiWindowFlags_NoCollapse)) {
        if (isOnlineSession())
            coloured(kWarning, "You are in an online session: commands, scripts and tuning are off until it ends.");
        else if (!host_.isReady())
            coloured(kWarning, "Waiting for the game's scripts to start...");
        if (ImGui::BeginTabBar("pages")) {
            const ImGuiTabItemFlags show = showConsole_ ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            showConsole_ = false;
            if (ImGui::BeginTabItem("Console", nullptr, show)) {
                drawConsole();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Natives")) {
                drawNatives();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Tuning")) {
                drawTuning();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Scripts")) {
                drawScripts();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
    if (!keepOpen)
        open_ = false;
}

// Console ---------------------------------------------------------------------------------------

void ConsoleWindow::drawConsole()
{
    log().update(lines_, revision_);
    const float inputHeight = ImGui::GetFrameHeightWithSpacing();
    if (ImGui::BeginChild("output", ImVec2(0, -inputHeight), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
        const float place = ImGui::GetScrollY();
        if (place >= ImGui::GetScrollMaxY() - 1.0f)
            followOutput_ = true;
        else if (place < lastPlace_ - 1.0f) // scrolled up to read something
            followOutput_ = false;
        lastPlace_ = place;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(lines_.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const LogLine& line = lines_[static_cast<std::size_t>(i)];
                ImGui::PushID(i);
                ImGui::PushStyleColor(ImGuiCol_Text, colourOf(line.level));
                const std::string shown = (line.level == Level::Input ? "> " : "") + line.text;
                if (ImGui::Selectable(shown.empty() ? " " : shown.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) && ImGui::IsMouseDoubleClicked(0))
                    ImGui::SetClipboardText(line.text.c_str());
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
        }
        if (followOutput_)
            ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();

    if (justOpened_) {
        ImGui::SetKeyboardFocusHere();
        justOpened_ = false;
    }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##input", "Type help, or a native like Amax.GetNumVehicles().  Tab completes, arrow up repeats.", input_, sizeof(input_),
                                 ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory | ImGuiInputTextFlags_CallbackCompletion,
                                 &onInputKey, this)) {
        if (const std::string line(trimmed(input_)); !line.empty()) {
            std::erase(history_, line);
            history_.push_back(line);
            host_.submit(line);
        }
        historyPlace_ = -1;
        input_[0] = '\0';
        ImGui::SetKeyboardFocusHere(-1);
    }
}

int ConsoleWindow::onInputKey(ImGuiInputTextCallbackData* data)
{
    auto& self = *static_cast<ConsoleWindow*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory)
        self.browseHistory(*data);
    else
        self.completeWord(*data);
    return 0;
}

void ConsoleWindow::browseHistory(ImGuiInputTextCallbackData& data)
{
    const int count = static_cast<int>(history_.size());
    if (data.EventKey == ImGuiKey_UpArrow)
        historyPlace_ = historyPlace_ < 0 ? count - 1 : std::max(historyPlace_ - 1, 0);
    else if (historyPlace_ >= 0)
        historyPlace_ = historyPlace_ + 1 < count ? historyPlace_ + 1 : -1;
    data.DeleteChars(0, data.BufTextLen);
    if (historyPlace_ >= 0)
        data.InsertChars(0, history_[static_cast<std::size_t>(historyPlace_)].c_str());
}

void ConsoleWindow::completeWord(ImGuiInputTextCallbackData& data)
{
    const std::string_view typed(data.Buf, static_cast<std::size_t>(data.CursorPos));
    const auto isNamePart = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '.'; };
    std::size_t start = typed.size();
    while (start > 0 && isNamePart(typed[start - 1]))
        --start;
    const std::string_view word = typed.substr(start);
    if (word.empty())
        return;

    std::vector<std::string_view> found;
    const auto consider = [&](std::string_view name) {
        if (name.size() >= word.size() && compareNoCase(name.substr(0, word.size()), word) == 0)
            found.push_back(name);
    };
    for (const NativeInfo& native : natives_.all())
        consider(native.name);
    const std::vector<std::string> words = start == 0 ? host_.commandWords() : std::vector<std::string>();
    for (const std::string& command : words)
        consider(command);
    if (host_.isScriptThread())
        for (const blur::TuningVariable* variable : host_.tuning().all())
            consider(variable->name);
    if (found.empty())
        return;

    // As far as all of them are the same.
    std::string_view common = found.front();
    for (const std::string_view name : found) {
        std::size_t same = 0;
        while (same < common.size() && same < name.size() && common[same] == name[same])
            ++same;
        common = common.substr(0, same);
    }
    if (common.size() >= word.size()) {
        data.DeleteChars(static_cast<int>(start), static_cast<int>(word.size()));
        data.InsertChars(static_cast<int>(start), common.data(), common.data() + common.size());
    }
    if (found.size() > 1) {
        std::string list;
        for (std::size_t i = 0; i < std::min<std::size_t>(found.size(), 24); ++i)
            list += (i > 0 ? "   " : "") + std::string(found[i]);
        log().add(Level::Info, found.size() > 24 ? std::format("{}   ... {} in all", list, found.size()) : list);
    }
}

// Natives ---------------------------------------------------------------------------------------

void ConsoleWindow::drawNatives()
{
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.45f);
    ImGui::InputTextWithHint("##nativefilter", "search, for example: vehicle", nativeFilter_, sizeof(nativeFilter_));

    if (foundNativesFor_ != nativeFilter_) {
        foundNativesFor_ = nativeFilter_;
        foundNatives_ = natives_.search(nativeFilter_);
    }
    const std::vector<const NativeInfo*>& shown = foundNatives_;
    ImGui::SameLine();
    coloured(kQuiet, std::format("{} functions of the game", shown.size()));

    if (ImGui::BeginChild("list", ImVec2(ImGui::GetContentRegionAvail().x * 0.45f, 0))) {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(shown.size()));
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const NativeInfo& native = *shown[static_cast<std::size_t>(i)];
                const bool dim = native.has("empty") || native.has("console");
                if (dim)
                    ImGui::PushStyleColor(ImGuiCol_Text, kQuiet);
                if (ImGui::Selectable(std::string(native.name).c_str(), selected_ == &native))
                    selected_ = &native;
                if (dim)
                    ImGui::PopStyleColor();
            }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("details", ImVec2(0, 0))) {
        if (selected_ != nullptr)
            drawNative(*selected_);
        else
            coloured(kQuiet, "Choose a function on the left.");
    }
    ImGui::EndChild();
}

void ConsoleWindow::drawNative(const NativeInfo& native)
{
    coloured(kAccent, native.name);
    wrapped(std::format("{}({})", native.name, native.arguments));
    coloured(kQuiet, native.returns.empty() ? "returns nothing" : std::format("returns {}", native.returns));
    ImGui::Spacing();
    wrapped(native.what);
    if (!native.use.empty())
        wrapped(std::format("Use: {}", native.use));
    if (native.has("empty"))
        coloured(kWarning, "Empty in the PC version: it does nothing.");
    if (native.has("race"))
        coloured(kQuiet, "Works while a race is running.");
    if (native.has("online"))
        coloured(kQuiet, "Belongs to online play or its services.");
    if (native.has("save"))
        coloured(kWarning, "Changes your save game.");
    if (!native.examples.empty()) {
        ImGui::Spacing();
        coloured(kQuiet, "How the game's own scripts call it:");
        for (const std::string_view example : native.examples)
            wrapped(example);
    }
    ImGui::Spacing();
    if (ImGui::Button("Use in console"))
        propose(std::format("{}({}", native.name, native.arguments.empty() ? ")" : ""));
}

// Tuning ----------------------------------------------------------------------------------------

/// The editor for one value. Returns true when it was changed.
bool ConsoleWindow::drawTuningValue(blur::TuningVariable& variable)
{
    TuningValue value = currentValue(variable);
    bool edited = false;
    ImGui::SetNextItemWidth(-1);
    switch (variable.type()) {
    case blur::TuningType::Bool: {
        bool on = value.number != 0;
        edited = ImGui::Checkbox("##value", &on);
        value.number = on ? 1 : 0;
        break;
    }
    case blur::TuningType::Int: {
        int number = static_cast<int>(value.number);
        edited = ImGui::DragInt("##value", &number, 0.1f);
        value.number = number;
        break;
    }
    case blur::TuningType::Float: {
        auto number = static_cast<float>(value.number);
        const float range = variable.hasRange() ? std::abs(variable.real.max - variable.real.min) : std::abs(number);
        edited = ImGui::DragFloat("##value", &number, std::max(range / 400.0f, 0.001f), 0.0f, 0.0f, "%.4g");
        value.number = number;
        break;
    }
    case blur::TuningType::Enum:
        if (ImGui::BeginCombo("##value", describeValue(variable, value).c_str())) {
            for (const blur::TuningChoice* choice = variable.choices; choice->name != nullptr; ++choice)
                if (ImGui::Selectable(choice->name, choice->value == static_cast<int>(value.number))) {
                    value.number = choice->value;
                    edited = true;
                }
            ImGui::EndCombo();
        }
        break;
    case blur::TuningType::Vector2: edited = ImGui::DragFloat2("##value", value.vector.data(), 0.01f, 0.0f, 0.0f, "%.4g"); break;
    case blur::TuningType::Vector3: edited = ImGui::DragFloat3("##value", value.vector.data(), 0.01f, 0.0f, 0.0f, "%.4g"); break;
    case blur::TuningType::Vector4: edited = ImGui::DragFloat4("##value", value.vector.data(), 0.01f, 0.0f, 0.0f, "%.4g"); break;
    case blur::TuningType::Colour: edited = ImGui::ColorEdit4("##value", value.vector.data(), ImGuiColorEditFlags_Float); break;
    case blur::TuningType::Action:
        if (ImGui::Button("Run")) {
            host_.checkAllowed(variable.name);
            host_.tuning().run(variable);
            message_ = std::format("{} done", variable.name);
        }
        break;
    default: text(value.text.empty() ? "(empty)" : value.text); break;
    }
    if (edited)
        host_.tuning().set(variable, value);
    return edited;
}

void ConsoleWindow::drawTuning()
{
    if (!host_.isScriptThread() || isOnlineSession()) {
        coloured(kQuiet, "Not available while the game is loading or online.");
        return;
    }
    Tuning& tuning = host_.tuning();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.40f);
    ImGui::InputTextWithHint("##tuningfilter", "search, for example: gravity", tuningFilter_, sizeof(tuningFilter_));
    ImGui::SameLine();
    ImGui::Checkbox("only changed", &onlyChanged_);
    ImGui::SameLine();
    ImGui::Checkbox("hide unused", &hideUnused_);

    if (const int revision = tuning.revision(); foundVariablesFor_ != tuningFilter_ || foundVariablesIn_ != revision) {
        foundVariablesFor_ = tuningFilter_;
        foundVariablesIn_ = revision;
        foundVariables_ = host_.findVariables(tuningFilter_);
    }
    std::vector<blur::TuningVariable*> shown = foundVariables_;
    std::erase_if(shown, [&](const blur::TuningVariable* variable) {
        const TuningNote* note = hideUnused_ ? natives_.tuningNote(variable->name) : nullptr;
        return (onlyChanged_ && !tuning.changed(*variable)) || (note != nullptr && note->has("unused"));
    });
    ImGui::SameLine();
    coloured(kQuiet, std::format("{} shown", shown.size()));

    const float footer = ImGui::GetFrameHeightWithSpacing();
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable;
    if (ImGui::BeginTable("variables", 3, flags, ImVec2(0, -footer))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Variable", ImGuiTableColumnFlags_WidthStretch, 5.0f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("The game's own", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(shown.size()));
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                blur::TuningVariable& variable = *shown[static_cast<std::size_t>(i)];
                const bool changed = tuning.changed(variable);
                ImGui::PushID(&variable);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                coloured(changed ? kAccent : colourOf(Level::Info), variable.name);
                if (const TuningNote* note = natives_.tuningNote(variable.name); note != nullptr && ImGui::IsItemHovered())
                    explain(*note);
                ImGui::TableNextColumn();
                try {
                    if (drawTuningValue(variable))
                        message_.clear();
                } catch (const std::exception& error) {
                    message_ = error.what();
                }
                ImGui::TableNextColumn();
                if (changed) {
                    if (ImGui::SmallButton("back to"))
                        tuning.reset(variable);
                    ImGui::SameLine();
                    text(tuning.originalText(variable));
                }
                ImGui::PopID();
            }
        ImGui::EndTable();
    }

    ImGui::BeginDisabled(tuning.changedCount() == 0);
    if (ImGui::Button("Reset all"))
        tuning.resetAll();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Keep for next start")) {
        try {
            message_ = std::format("{} variables written to tuning.ini", tuning.save(host_.settings().scripts / "tuning.ini"));
        } catch (const std::exception& error) {
            message_ = error.what();
        }
    }
    ImGui::SameLine();
    coloured(kQuiet, message_.empty() ? std::format("{} changed", tuning.changedCount()) : message_);
}

// Scripts ---------------------------------------------------------------------------------------

void ConsoleWindow::drawScripts()
{
    if (ImGui::Button("Reload all"))
        host_.submit("reload");
    ImGui::SameLine();
    coloured(kQuiet, std::format("Put .lua files into {}", host_.settings().scripts.string()));
    ImGui::Separator();
    const auto scripts = host_.scripts();
    if (scripts.empty())
        coloured(kQuiet, "No scripts yet.");
    for (const ScriptHost::ScriptInfo& script : scripts) {
        coloured(!script.error.empty() ? kError : script.note.empty() ? kGood : kQuiet, script.name);
        if (!script.note.empty()) {
            ImGui::SameLine();
            coloured(kQuiet, script.note);
        }
        if (!script.error.empty()) {
            ImGui::Indent();
            wrapped(script.error);
            ImGui::Unindent();
        }
    }
}

} // namespace bsh
