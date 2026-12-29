#pragma once
// The songs of a race: which one plays, what the game's files say about it, and another one instead. See Music.cpp.

#include <optional>
#include <string>

namespace bsh::music {

struct Song {
    int track = 0;    ///< from 0, in the order of the game's files
    int count = 0;    ///< how many there are
    std::string wave; ///< what the game's files call it: "AtomicMoog"
};

/// What the game's files say about a song. What they don't is empty.
struct About {
    std::string json;    ///< its title and artist, if they stand beside the songs, as 26Viewer writes them: {"title": "...", "artist": "..."}
    std::string cover;   ///< its cover from the same place, as an address that a web page can show: data:image/jpeg;base64,...
    std::string written; ///< how a music mod writes its name in the game's texts, with all blanks and signs
};

/// Once, at the start. Without it, or in another Blur.exe, all others say "nothing".
void start();

/// Nothing while no song of a race plays. Only on the game's main thread, like all the others.
std::optional<Song> song();

/// Reads files, so it takes a moment: once for each song is enough.
About about(const std::string& wave);

/// 1: the next song, as when one ends. -1: the one before. False when none plays now.
bool skip(int direction);

/// Once per picture: between two songs something has to wait for a moment.
void update();

} // namespace bsh::music
