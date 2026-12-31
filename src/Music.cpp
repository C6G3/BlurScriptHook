#include "Music.hpp"

#include "Guard.hpp"
#include "Hook.hpp"
#include "Log.hpp"
#include "game/Addresses.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string_view>
#include <utility>
#include <vector>

// Blur plays its music with a sound graph like those of its cars: "Music_Controller", audio\dat\music_controller.dat. Of its parts these matter
// here:
//
//   InGameMusic00, 01...                 one song each, a sound that plays once
//   InGameLicensedMusicNextTrackScript   runs when a song ends: draws the number of the next one, and then runs the next script
//   InGameLicensedMusicPlayScript        looks which number was drawn, and starts the song of this number
//   InGameLicensedMusicStopScript        stops all songs
//
// Which part holds the number, and which number is which song, stands in the play script itself. The game draws the songs by lot. Where the script also
// says which number comes after each, they have an order.
//
// The graph exists twice. The game's thread only has what goes into it and comes out, with the numbers that the sound thread has for that. The
// sound thread has the parts themselves, with their names from the file, and what each one holds at the moment. The plugin only looks at that.
//
// For another song it asks two of the scripts to run: first the one that stops, and when all is silent, the one that starts. A script runs in
// the graph's next step when a byte among its values says so; the game sets the same byte when a gate or an event asks for it. But it may
// only be set between two steps, on the sound thread. So the plugin lets the game send that thread one of its own orders ("fire this action")
// with a number that no graph has, and steps in where it is carried out.

namespace bsh::music {
namespace {

using namespace std::chrono_literals;
using blur::memoryAt;
using Clock = std::chrono::steady_clock;
using Address = std::uintptr_t;
using Number = std::uint32_t; ///< of something that goes in or out: its graph on the sound thread in the lower half, its place in the upper

/// What must stand there, or this is another Blur.exe and the music stays alone. (GameCheck.cpp would switch the whole plugin off.)
struct Known {
    Address address;
    std::array<unsigned char, 8> bytes;
};
constexpr Known kSendFire{0x00550990, {0x83, 0xEC, 0x08, 0x8B, 0x44, 0x24, 0x0C, 0x6A}}; ///< on the game's thread: "fire" this number
constexpr Known kFire{0x0054EE10, {0x51, 0x8B, 0x44, 0x24, 0x08, 0x56, 0x8B, 0xF1}};     ///< on the sound thread: tables in ECX, a number
/// The tables of the functions of these kinds of objects.
constexpr Known kMusicKind{0x00EF75CC, {0x60, 0xD9, 0xC9, 0x00, 0x50, 0x5B, 0xC9, 0x00}};
constexpr Known kSongKind{0x00E86CF8, {0x80, 0x86, 0x56, 0x00, 0x30, 0xFD, 0x56, 0x00}};
constexpr Known kScriptKind{0x00E87FD0, {0x80, 0x86, 0x56, 0x00, 0xF0, 0x24, 0x58, 0x00}};

/// The game's audio on its own thread: here stands the list of its parts, and the fourth is the music.
constexpr Address kAudio = 0x0111D1E8;
constexpr Number kMusicPart = 3;
constexpr Address kControllerOffset = 0x820;                                          ///< of the music: what it calls Music_Controller by
constexpr Address kGraphsOffset = 0x40C, kGraphCountOffset = 0x412, kFreeOffset = 0x414; ///< of the music: all its graphs
constexpr Address kNumbersOffset = 0x14, kNumberCountOffset = 0x1C;                     ///< of a graph: the numbers of what goes in and out

/// The engine that plays, on the sound thread, and its table of graphs: a mark for each one, what is in use, and how many there are.
constexpr Address kEngine = 0x0113FBDC, kTablesOffset = 0x1C;
constexpr Address kGraphs = 0xA034, kGraphMarks = 0x12038, kGraphCount = 0x12034;
constexpr std::uint8_t kInUse = 4;
constexpr Address kKindOffset = 0x48, kValuesOffset = 0x54;                  ///< of a graph there
constexpr Address kTextsOffset = 0x00, kRecordsOffset = 0x10, kPartCountOffset = 0x4C, kPartsOffset = 0x50; ///< of the kind of a graph: its file
constexpr Address kRecordOffset = 0x10, kValueOffset = 0x14;                 ///< of a part
constexpr Address kNameInRecord = 0, kWaveInRecord = 8;                      ///< of what the file says about a part, and between them the bank
constexpr Address kPlaysOffset = 0x18;                                       ///< of the values of a song: not 0 as long as it plays
constexpr Address kRunsOffset = 0x48;                                        ///< of the values of a script: 1 to run it
constexpr Address kCodeOffset = 0x18, kCodeLengthInRecord = 4;               ///< of a script: where its orders are among the records, and how many words
/// Send: part, message. Store what was pushed: part. Push: number. Jump: where to. End. Compare: part, number.
enum Code : Number { kSend = 0x1000, kStore = 0x1002, kPush = 0x1004, kJumpIfSame = 0x1101, kEnd = 0x1202, kCompare = 0x1317 };

constexpr Number kNobody = 0xFFFFFFFF; ///< the plugin's own number: no graph has it, and the game never sends it
constexpr std::size_t kMostSongs = 100;

bool isReadable(Address address)
{
    MEMORY_BASIC_INFORMATION memory{};
    return VirtualQuery(reinterpret_cast<const void*>(address), &memory, sizeof(memory)) != 0 && memory.State == MEM_COMMIT && (memory.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0;
}

bool matches(const Known& known, Address address)
{
    return isReadable(address) && std::memcmp(reinterpret_cast<const void*>(address), known.bytes.data(), known.bytes.size()) == 0;
}

/// Where the function is, or 0 when it is another one. In a second Blur.exe of the same version it was moved, and a jump stands in its old
/// place.
Address functionAt(const Known& known)
{
    if (matches(known, known.address))
        return known.address;
    const auto* found = reinterpret_cast<const unsigned char*>(known.address);
    Address moved = 0;
    if (found[0] == 0xE9)
        moved = known.address + 5 + memoryAt<std::int32_t>(known.address + 1);
    else if (found[0] == 0xFF && found[1] == 0x25)
        moved = *memoryAt<const Address*>(known.address + 2);
    return moved != 0 && matches(known, moved) ? moved : 0;
}

bool g_isKnown = false;
int g_mistakes = 0;
Address g_sendFire = 0;
std::vector<int> g_heard; ///< the songs that were seen playing, the last one at the end; the game's thread only

/// What the sound thread shall do.
struct Order {
    enum class What { Nothing, Stop, Start } what = What::Nothing;
    Number graph = 0;         ///< the place of Music_Controller in the sound thread's table
    std::optional<int> number; ///< for Start: that of a song. Without it the game draws one, as when a song has ended
};
std::mutex g_orderLock;
Order g_order;
void(__fastcall* g_fire)(Address tables, void*, Number) = nullptr;

/// What follows once the songs are silent, and nobody wants yet another one; the game's thread only.
struct Start {
    Order order;
    Clock::time_point from, latest;
};
std::optional<Start> g_start;
constexpr auto kMoment = 150ms; ///< between two clicks of somebody who skips several songs

/// The place of Music_Controller in the sound thread's table. Every number of what goes into it says so.
std::optional<Number> placeOfController()
{
    const Address parts = memoryAt<Address>(kAudio);
    const Address music = parts != 0 ? memoryAt<Address>(parts + kMusicPart * sizeof(Address)) : 0;
    if (music == 0 || memoryAt<Address>(music) != kMusicKind.address)
        return std::nullopt;
    const Address name = memoryAt<Address>(music + kControllerOffset);
    if (name == 0)
        return std::nullopt;
    const Number called = memoryAt<Number>(name), part = memoryAt<Number>(name + 4) & 0xFFFF, place = called & 0xFFFF;
    if (called == 0 || part != kMusicPart || place >= memoryAt<std::uint16_t>(music + kGraphCountOffset)
        || (memoryAt<Number>(music + kFreeOffset + place / 32 * 4) & 1u << place % 32) != 0)
        return std::nullopt;
    const Address entry = memoryAt<Address>(music + kGraphsOffset) + 8 * place;
    const Address graph = memoryAt<std::uint16_t>(entry + 4) == called >> 16 ? memoryAt<Address>(entry) : 0;
    if (graph == 0 || memoryAt<Address>(graph + kNumbersOffset) == 0 || memoryAt<Number>(graph + kNumberCountOffset) == 0)
        return std::nullopt;
    return memoryAt<Number>(memoryAt<Address>(graph + kNumbersOffset)) & 0xFFFF;
}

Address tables()
{
    const Address engine = memoryAt<Address>(kEngine);
    return engine != 0 ? engine + kTablesOffset : 0;
}

/// A graph on the sound thread, with the parts of it that matter here; 0 for one that isn't there.
struct Graph {
    Address at = 0;
    Address next = 0, play = 0, stop = 0; ///< scripts
    Address drawn = 0;                    ///< what holds the number that the play script looks at
    Address type = 0, inGame = 0, goesOn = 0; ///< numbers: the option for the music (0 is off), whether a race runs, and whether its music does
    std::vector<Address> songs;           ///< by the numbers in their names

    /// What the play script does for a number.
    struct Case {
        int number = 0, track = 0;
        std::optional<int> after; ///< the number of the song that comes then, where the songs have an order
    };
    std::vector<Case> cases;

    Address valuesOf(Address part) const { return memoryAt<Address>(at + kValuesOffset) + memoryAt<Number>(part + kValueOffset); }
    Address recordOf(Address part) const { return memoryAt<Address>(memoryAt<Address>(at + kKindOffset) + kRecordsOffset) + memoryAt<Number>(part + kRecordOffset); }
    std::string_view textOf(Address part, Address field) const
    {
        return reinterpret_cast<const char*>(memoryAt<Address>(memoryAt<Address>(at + kKindOffset) + kTextsOffset) + memoryAt<Number>(recordOf(part) + field));
    }
    float numberOf(Address part) const { return part != 0 ? memoryAt<float>(valuesOf(part)) : 0.0f; }
    /// Whether this is a race with music in it, also when no song plays at the moment.
    bool wantsMusic() const { return numberOf(type) > 0.5f && numberOf(inGame) > 0.5f; }
    std::optional<int> playing() const
    {
        const auto plays = [this](Address song) { return song != 0 && memoryAt<Number>(valuesOf(song) + kPlaysOffset) != 0; };
        const auto found = std::ranges::find_if(songs, plays);
        return found != songs.end() ? std::optional(static_cast<int>(found - songs.begin())) : std::nullopt;
    }
    /// Reads the play script. It begins with "compare with 0, and if it is that, go to...", one after the other. Where it goes to it sends a song the
    /// message "play", and in a graph with an order it also puts down which number is next.
    void readPlayScript()
    {
        if (play == 0)
            return;
        const Address kind = memoryAt<Address>(at + kKindOffset);
        const auto* const code = reinterpret_cast<const Number*>(memoryAt<Address>(kind + kRecordsOffset) + memoryAt<Number>(play + kCodeOffset));
        const Number length = memoryAt<std::uint16_t>(recordOf(play) + kCodeLengthInRecord);
        for (Number i = 0; i + 5 <= length && code[i] == kCompare && code[i + 3] == kJumpIfSame; i += 5) {
            Number to = code[i + 4];
            if (to + 3 > length || code[to] != kSend)
                continue;
            const auto song = std::ranges::find(songs, partAt(kind, code[to + 1] >> 16));
            if (song == songs.end())
                continue;
            drawn = partAt(kind, code[i + 1] >> 16);
            Case one{static_cast<int>(std::bit_cast<float>(code[i + 2])), static_cast<int>(song - songs.begin()), std::nullopt};
            to += 3;
            if (to + 4 <= length && code[to] == kPush && code[to + 2] == kStore && partAt(kind, code[to + 3] >> 16) == drawn)
                one.after = static_cast<int>(std::bit_cast<float>(code[to + 1]));
            cases.push_back(one);
        }
    }
    /// For the number, for the song, or for the one after which this number comes. Null when there is none.
    const Case* caseOf(int number) const { return found(std::ranges::find(cases, number, &Case::number)); }
    const Case* caseOfSong(int track) const { return found(std::ranges::find(cases, track, &Case::track)); }
    const Case* caseBefore(int number) const { return found(std::ranges::find(cases, std::optional(number), &Case::after)); }
    bool hasOrder() const { return !cases.empty() && std::ranges::all_of(cases, [](const Case& one) { return one.after.has_value(); }); }

    /// By its number in the file.
    static Address partAt(Address kind, Number number)
    {
        const Address list = memoryAt<Address>(kind + kPartsOffset) + sizeof(Number); // where each part is, and then the parts
        return list + sizeof(Number) * memoryAt<Number>(kind + kPartCountOffset) + memoryAt<Number>(list + sizeof(Number) * number);
    }
    Song about(int track) const { return {track, static_cast<int>(songs.size()), std::string(textOf(songs[track], kWaveInRecord))}; }

private:
    const Case* found(std::vector<Case>::const_iterator one) const { return one != cases.end() ? &*one : nullptr; }
};

/// `place` is that in the table of the sound thread.
std::optional<Graph> graphAt(Address tables, Number place)
{
    if (tables == 0 || place >= memoryAt<Number>(tables + kGraphCount) || (memoryAt<std::uint8_t>(tables + kGraphMarks + place) & kInUse) == 0)
        return std::nullopt;
    Graph graph{memoryAt<Address>(tables + kGraphs + place * sizeof(Address))};
    const Address kind = graph.at != 0 ? memoryAt<Address>(graph.at + kKindOffset) : 0;
    if (kind == 0)
        return std::nullopt;
    const Number count = memoryAt<Number>(kind + kPartCountOffset);
    for (Number i = 0; i < count; ++i) {
        const Address part = Graph::partAt(kind, i);
        const Address functions = memoryAt<Address>(part);
        if (functions == kSongKind.address) {
            constexpr std::string_view kSong = "InGameMusic";
            const std::string_view name = graph.textOf(part, kNameInRecord), digits = name.starts_with(kSong) ? name.substr(kSong.size()) : "";
            std::size_t number = 0;
            if (digits.empty() || std::from_chars(digits.data(), digits.data() + digits.size(), number).ptr != digits.data() + digits.size() || number >= kMostSongs)
                continue;
            graph.songs.resize(std::max(graph.songs.size(), number + 1));
            graph.songs[number] = part;
            continue;
        }
        const std::string_view called = graph.textOf(part, kNameInRecord);
        for (const auto& [name, field] : {std::pair{std::string_view("MusicType"), &Graph::type}, {"InGameVariable", &Graph::inGame}, {"InGameMusicPlayingVariable", &Graph::goesOn}})
            if (called == name)
                graph.*field = part;
        struct Named {
            Address functions;
            std::string_view name;
            Address Graph::*part;
        };
        constexpr Named kNamed[] = {{kScriptKind.address, "InGameLicensedMusicNextTrackScript", &Graph::next},
                                    {kScriptKind.address, "InGameLicensedMusicPlayScript", &Graph::play},
                                    {kScriptKind.address, "InGameLicensedMusicStopScript", &Graph::stop}};
        for (const Named& one : kNamed)
            if (functions == one.functions && called == one.name)
                graph.*one.part = part;
    }
    graph.readPlayScript();
    return graph;
}

/// On the sound thread, between two steps of its graphs.
void carryOut(Address tables, const Order& order)
{
    const std::optional<Graph> graph = graphAt(tables, order.graph);
    if (!graph)
        return;
    const Address script = order.what == Order::What::Stop ? graph->stop : order.number ? graph->play : graph->next;
    if (script == 0 || (order.number && graph->drawn == 0))
        return;
    if (order.number)
        memoryAt<float>(graph->valuesOf(graph->drawn)) = static_cast<float>(*order.number);
    memoryAt<std::uint8_t>(graph->valuesOf(script) + kRunsOffset) = 1;
}

void __fastcall onFire(Address tables, void* unused, Number number)
{
    if (number != kNobody) {
        g_fire(tables, unused, number);
        return;
    }
    Order order;
    {
        const std::scoped_lock lock(g_orderLock);
        order = std::exchange(g_order, {});
    }
    if (order.what == Order::What::Nothing)
        return;
    auto work = [&] { carryOut(tables, order); };
    Crash crash;
    if (!runGuarded(work, crash)) {
        g_isKnown = false;
        failure("Skipping a song went wrong ({}). The songs stay as they come until the next start.", crash.describe());
    }
}

/// Everything that only looks at the game: a mistake there says "nothing", and the game goes on. One can happen when the sound thread takes
/// something away at that moment; many mean that something is different here.
template <class Callable>
auto carefully(Callable&& callable) -> decltype(callable())
{
    constexpr int kMostMistakes = 5;
    decltype(callable()) answer{};
    if (!g_isKnown)
        return answer;
    auto work = [&] { answer = callable(); };
    Crash crash;
    if (runGuarded(work, crash))
        return answer;
    if (++g_mistakes == kMostMistakes) {
        g_isKnown = false;
        failure("Reading the game's music went wrong ({}). Nothing more is said about it until the next start.", crash.describe());
    }
    return {};
}

/// Music_Controller as it is now on the sound thread. Only to look at.
std::optional<Graph> musicNow()
{
    const std::optional<Number> place = placeOfController();
    return place ? graphAt(tables(), *place) : std::nullopt;
}

/// Lets the sound thread carry it out.
void give(const Order& order)
{
    {
        const std::scoped_lock lock(g_orderLock);
        g_order = order;
    }
    using Send = void(__fastcall*)(Address engine, void*, Number);
    reinterpret_cast<Send>(g_sendFire)(memoryAt<Address>(kEngine), nullptr, kNobody);
}

/// The number of the song beside the last one that was heard. Without it the game draws one.
std::optional<int> nextTo(const Graph& graph, int direction)
{
    const Graph::Case* last = g_heard.empty() ? nullptr : graph.caseOfSong(g_heard.back());
    if (last == nullptr || !graph.hasOrder())
        return std::nullopt;
    const Graph::Case* wanted = direction > 0 ? graph.caseOf(*last->after) : graph.caseBefore(last->number);
    return wanted != nullptr ? std::optional(wanted->number) : std::nullopt;
}

/// Stops the songs, and starts another one after this moment. `number` is as in Order.
void change(std::optional<int> number, Clock::duration moment)
{
    const Number graph = placeOfController().value_or(0);
    if (!g_start)
        give({Order::What::Stop, graph, std::nullopt});
    const Clock::time_point now = Clock::now();
    g_start = {{Order::What::Start, graph, number}, now + moment, now + 1s};
}

void remember(int track)
{
    if (!g_heard.empty() && g_heard.back() == track)
        return;
    g_heard.push_back(track);
    if (g_heard.size() > 100)
        g_heard.erase(g_heard.begin());
}

} // namespace

void start()
{
    for (const Known& kind : {kMusicKind, kSongKind, kScriptKind}) {
        if (!matches(kind, kind.address)) {
            warning("the game's music is another one here (0x{:08X}); scripts won't know its songs", kind.address);
            return;
        }
    }
    g_sendFire = functionAt(kSendFire);
    const Address fire = functionAt(kFire);
    if (g_sendFire == 0 || fire == 0) {
        warning("the game's music is another one here; scripts won't know its songs");
        return;
    }
    if (!hook(fire, &onFire, g_fire)) {
        warning("The sound thread could not be hooked; scripts won't know the game's songs.");
        return;
    }
    g_isKnown = true;
}

std::optional<Song> song()
{
    return carefully([]() -> std::optional<Song> {
        const std::optional<Graph> graph = musicNow();
        if (!graph)
            return std::nullopt;
        if (g_start && g_start->order.number)
            if (const Graph::Case* coming = graph->caseOf(*g_start->order.number))
                return graph->about(coming->track);
        const std::optional<int> track = graph->playing();
        if (!track)
            return std::nullopt;
        remember(*track);
        return graph->about(*track);
    });
}

bool skip(int direction)
{
    return carefully([&] {
        const std::optional<Graph> graph = musicNow();
        const std::optional<int> track = graph ? graph->playing() : std::nullopt;
        if (!graph || (!track && !g_start && !graph->wantsMusic()))
            return false;
        if (!track && !g_start) { // the music has stopped: then it goes on from the last song
            change(nextTo(*graph, direction), 0ms);
            return true;
        }
        if (graph->hasOrder()) { // from the one that plays, or that is about to start
            const Graph::Case* now = g_start && g_start->order.number ? graph->caseOf(*g_start->order.number) : track ? graph->caseOfSong(*track) : nullptr;
            const Graph::Case* wanted = now == nullptr ? nullptr : direction > 0 ? graph->caseOf(*now->after) : graph->caseBefore(now->number);
            if (wanted != nullptr) {
                change(wanted->number, kMoment);
                return true;
            }
        }
        if (track && !g_start)
            remember(*track);
        if (direction > 0) {
            if (!g_start || g_start->order.number) // otherwise the game is about to draw one
                change(std::nullopt, 50ms);
            return true;
        }
        if (g_heard.size() > 1)
            g_heard.pop_back();
        const int count = static_cast<int>(graph->songs.size());
        const int before = !g_heard.empty() && g_heard.back() != track ? g_heard.back() : (track.value_or(0) + count - 1) % count;
        if (const Graph::Case* wanted = graph->caseOfSong(before))
            change(wanted->number, kMoment);
        return true;
    });
}

namespace {

/// A song that somebody has picked out by its number instead of "music on" is the only one: when it ends, the game says that there is no more music, and it
/// stays silent for the rest of the race. Then the next song begins here.
void keepGoing(Clock::time_point now)
{
    constexpr auto kLook = 1s, kSilence = 2s;
    static Clock::time_point next;
    static std::optional<Clock::time_point> silentSince;
    if (g_start || now < next)
        return;
    next = now + kLook;
    carefully([&] {
        const std::optional<Graph> graph = musicNow();
        if (graph && graph->playing())
            remember(*graph->playing());
        const bool hasStopped = graph && graph->goesOn != 0 && !graph->playing() && graph->wantsMusic() && graph->numberOf(graph->goesOn) < 0.5f && !g_heard.empty();
        if (!hasStopped)
            silentSince.reset();
        else if (!silentSince)
            silentSince = now;
        else if (now - *silentSince >= kSilence) {
            silentSince.reset();
            change(nextTo(*graph, 1), 0ms);
        }
        return true;
    });
}

} // namespace

void update()
{
    const Clock::time_point now = Clock::now();
    keepGoing(now);
    if (!g_start || now < g_start->from)
        return;
    carefully([&] {
        const std::optional<Graph> graph = musicNow();
        if (graph && graph->playing() && now < g_start->latest)
            return false; // not silent yet
        if (graph)
            give(g_start->order);
        g_start.reset();
        return true;
    });
}

} // namespace bsh::music
