#pragma once
// What you see after pressing F8: the console, the list of natives, the tuning variables and
// the loaded scripts.

#include "Log.hpp"
#include "NativeList.hpp"
#include "ScriptHost.hpp"

#include <atomic>
#include <string>
#include <vector>

struct ImGuiInputTextCallbackData;

namespace bsh {

class ConsoleWindow {
public:
    ConsoleWindow(ScriptHost& host, const NativeList& natives) : host_(host), natives_(natives) {}

    void toggle();
    bool isOpen() const { return open_; }
    void draw(float scale);

    static void applyStyle(float scale);

private:
    void drawConsole();
    void drawNatives();
    void drawNative(const NativeInfo& native);
    void drawTuning();
    bool drawTuningValue(blur::TuningVariable& variable);
    void drawScripts();

    static int onInputKey(ImGuiInputTextCallbackData* data);
    void browseHistory(ImGuiInputTextCallbackData& data);
    void completeWord(ImGuiInputTextCallbackData& data);

    /// Writes into the input line and shows it.
    void propose(std::string text);

    ScriptHost& host_;
    const NativeList& natives_;

    std::atomic<bool> open_ = false;
    bool justOpened_ = false;
    bool showConsole_ = false;

    std::vector<LogLine> lines_;
    std::uint64_t revision_ = 0;
    bool followOutput_ = true;
    float lastPlace_ = 0;
    char input_[1024] = "";
    std::vector<std::string> history_;
    int historyPlace_ = -1; ///< -1: the line being typed

    char nativeFilter_[128] = "";
    std::vector<const NativeInfo*> foundNatives_;
    std::string foundNativesFor_ = "\n"; ///< the words they were found with; none yet
    const NativeInfo* selected_ = nullptr;

    char tuningFilter_[128] = "";
    std::vector<blur::TuningVariable*> foundVariables_;
    std::string foundVariablesFor_;
    int foundVariablesIn_ = 0; ///< Tuning::revision()
    bool onlyChanged_ = false;
    bool hideUnused_ = true;
    std::string message_; ///< under the tuning table
};

} // namespace bsh
