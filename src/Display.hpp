#pragma once
// What scripts want on the screen. They run on the game's script thread, the picture is drawn
// when the game shows a frame; this keeps the two apart.

#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace bsh {

/// A text or, when it has a width, a filled box.
struct Drawing {
    float x = 0; ///< 0 left, 1 right
    float y = 0; ///< 0 top, 1 bottom
    float width = 0;
    float height = 0;
    std::uint32_t colour = 0xFFFFFFFF; ///< alpha, blue, green, red
    float size = 1;                    ///< of the letters; 1 is normal
    float align = 0;                   ///< 0: x is the text's left end, 0.5: its middle, 1: its right end
    std::string text;
};

struct Notice {
    std::string text;
    std::chrono::steady_clock::time_point until;
};

class Display {
public:
    void notify(std::string text, double seconds)
    {
        const auto length = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds));
        const std::scoped_lock lock(mutex_);
        std::erase_if(notices_, [&](const Notice& n) { return n.text == text; }); // the same again: only once
        if (notices_.size() >= 6)
            notices_.erase(notices_.begin());
        notices_.push_back({std::move(text), std::chrono::steady_clock::now() + length});
    }

    /// Replaces what was drawn the frame before.
    void setDrawings(std::vector<Drawing> drawings)
    {
        const std::scoped_lock lock(mutex_);
        drawings_ = std::move(drawings);
    }

    std::vector<Notice> notices()
    {
        const std::scoped_lock lock(mutex_);
        std::erase_if(notices_, [now = std::chrono::steady_clock::now()](const Notice& n) { return n.until <= now; });
        return notices_;
    }

    std::vector<Drawing> drawings() const
    {
        const std::scoped_lock lock(mutex_);
        return drawings_;
    }

private:
    mutable std::mutex mutex_;
    std::vector<Notice> notices_;
    std::vector<Drawing> drawings_;
};

} // namespace bsh
