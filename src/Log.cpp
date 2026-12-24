#include "Log.hpp"

#include <windows.h>

namespace bsh {
namespace {

constexpr std::size_t kMostLines = 4000;

std::string_view mark(Level level)
{
    switch (level) {
    case Level::Input: return "> ";
    case Level::Result: return "= ";
    case Level::Warning: return "! ";
    case Level::Error: return "ERROR ";
    default: return "";
    }
}

} // namespace

Log& log()
{
    static Log instance;
    return instance;
}

void Log::open(const std::filesystem::path& file)
{
    const std::scoped_lock lock(mutex_);
    file_.open(file, std::ios::trunc);
}

void Log::add(Level level, std::string_view text)
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    const std::string time = std::format("{:02}:{:02}:{:02} ", now.wHour, now.wMinute, now.wSecond);

    const std::scoped_lock lock(mutex_);
    while (true) {
        const std::size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        if (file_)
            file_ << time << mark(level) << line << '\n';
        lines_.push_back({level, std::string(line)});
        if (end == std::string_view::npos)
            break;
        text.remove_prefix(end + 1);
    }
    if (file_)
        file_.flush(); // so the last words survive a crash
    if (lines_.size() > kMostLines)
        lines_.erase(lines_.begin(), lines_.begin() + static_cast<std::ptrdiff_t>(lines_.size() - kMostLines));
    ++revision_;
}

void Log::clear()
{
    const std::scoped_lock lock(mutex_);
    lines_.clear();
    ++revision_;
}

bool Log::update(std::vector<LogLine>& lines, std::uint64_t& revision) const
{
    const std::scoped_lock lock(mutex_);
    if (revision == revision_)
        return false;
    lines = lines_;
    revision = revision_;
    return true;
}

} // namespace bsh
