#pragma once
// Runs console commands and script files inside the game's own Lua.

#include "Display.hpp"
#include "Keys.hpp"
#include "Log.hpp"
#include "NativeList.hpp"
#include "ScriptFiles.hpp"
#include "Settings.hpp"
#include "Tuning.hpp"
#include "game/Lua.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace bsh {

class ScriptHost {
public:
    struct ScriptInfo {
        std::string name;
        std::string error; ///< empty while all is well
        std::string note;  ///< what it waits for; empty: it runs
    };

    /// `prelude` is the text of src/lua/prelude.lua.
    ScriptHost(const Settings& settings, std::string_view prelude, const NativeList& natives, Display& display);
    ~ScriptHost();

    // Called by the hooks, on the thread that runs the game's scripts ------------------------

    void onFrame(void* ui) noexcept;
    void onLuaClosing(void* ui);

    /// The game reports a native that was called with the wrong arguments.
    void onScriptWarning(std::string_view message);

    // From any thread --------------------------------------------------------------------------

    /// Runs one line as if it was typed into the console, at the next frame.
    void submit(std::string line);

    /// The same for another program: waits for the answer.
    std::string ask(std::string line, std::chrono::milliseconds patience);

    void keyPressed(int code);

    /// Something in the car was clicked that runs a function of a script (the plugin BlurTriggers).
    struct Click {
        int car = 0;
        std::string script, function, part, event;
        float amount = 1;
        std::string trigger;
        void(__cdecl* complain)(const char* text) = nullptr; ///< when the function can't be found
    };
    void clicked(Click click);

    /// A web page in the game says something (the plugin BlurCef): one in a window, or on a screen in a car. For a screen, `car` says
    /// which car that is, and `script` which file of its add-on goes with it. Without a `name` the screen has just come to life.
    struct PageNews {
        int page = 0, car = 0;
        std::string screen, script, name;
        std::string value; ///< JSON
    };
    void pageSaid(PageNews news);

    /// Scripts only run on the thread of the game's window. While a level loads, the game runs
    /// its menu scripts on another thread, and the world is only half there.
    void setMainThread(unsigned long id) { mainThread_ = id; }

    bool isReady() const { return ready_; }
    const GrabbedKeys& grabbedKeys() const { return grabbedKeys_; }
    std::vector<ScriptInfo> scripts() const;
    std::vector<std::string> commandWords() const;
    const Settings& settings() const { return settings_; }

    // Only on the thread that runs the scripts -------------------------------------------------

    bool isScriptThread() const;
    Tuning& tuning() { return tuning_; }

    /// Variables and commands with every word in their name, then those whose description has them.
    std::vector<blur::TuningVariable*> findVariables(std::string_view words);

    /// Throws std::runtime_error when the variable or command would change the save game and
    /// ProtectSave is on.
    void checkAllowed(std::string_view tuningName) const;

private:
    friend struct HostFunctions; // the functions that prelude.lua gets as "host"

    struct Answer {
        std::string text;
        bool done = false;
    };
    struct Line {
        std::string text;
        int remote = 0;
    };

    void frame(void* ui);
    void setGameSpeed(float speed);
    void keepGameSpeed();
    void switchCamera();
    void start(lua::State* L);
    bool invoke(lua::State* L, const char* entry, int arguments);
    void say(Level level, std::string_view text);
    void loadTuningFile();

    const Settings settings_;
    const ScriptFiles files_;
    const std::string_view prelude_;
    const NativeList& natives_;
    Display& display_;
    Tuning tuning_;

    lua::State* state_ = nullptr;
    bool failed_ = false;
    int problems_ = 0; ///< frames that ended with a C++ exception
    bool wasOnline_ = false;
    double lastFrame_ = 0;
    double deadline_ = 0;
    float gameSpeed_ = 1.0f; ///< what scripts want; 1 leaves it to the game
    const char* currentNative_ = nullptr;
    const Click* currentClick_ = nullptr;
    int answerTo_ = 0;
    std::vector<Drawing> drawings_;

    GrabbedKeys grabbedKeys_;
    std::atomic<unsigned long> mainThread_ = 0;
    std::atomic<unsigned long> scriptThread_ = 0;
    std::atomic<bool> ready_ = false;

    mutable std::mutex mutex_; // for everything below
    std::condition_variable answered_;
    std::vector<Line> lines_;
    std::vector<int> keys_;
    std::vector<Click> clicks_;
    std::vector<PageNews> pageNews_;
    std::map<int, Answer> answers_;
    int lastRemote_ = 0;
    std::vector<ScriptInfo> scripts_;
    std::vector<std::string> words_;
};

/// True while the game is in an online race or party. The plugin keeps out of those.
bool isOnlineSession();

/// Seconds since the plugin started.
double secondsNow();

} // namespace bsh
