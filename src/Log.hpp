#pragma once
// Everything the plugin has to say: written to BlurScriptHook.log and shown in the console.

#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace bsh {

enum class Level { Info, Input, Result, Warning, Error };

struct LogLine {
    Level level;
    std::string text;
};

/// Safe to use from every thread.
class Log {
public:
    void open(const std::filesystem::path& file);

    /// Adds a message; one with several lines becomes several lines.
    void add(Level level, std::string_view text);

    void clear();

    /// Copies the lines for the console window if something changed since `revision`.
    bool update(std::vector<LogLine>& lines, std::uint64_t& revision) const;

private:
    mutable std::mutex mutex_;
    std::ofstream file_;
    std::vector<LogLine> lines_;
    std::uint64_t revision_ = 1;
};

Log& log();

template <class... Args>
void info(std::format_string<Args...> format, Args&&... args)
{
    log().add(Level::Info, std::format(format, std::forward<Args>(args)...));
}

template <class... Args>
void warning(std::format_string<Args...> format, Args&&... args)
{
    log().add(Level::Warning, std::format(format, std::forward<Args>(args)...));
}

template <class... Args>
void failure(std::format_string<Args...> format, Args&&... args)
{
    log().add(Level::Error, std::format(format, std::forward<Args>(args)...));
}

} // namespace bsh
