#include "AddOns.hpp"

#include "Guard.hpp"
#include "Log.hpp"
#include "PakFile.hpp"
#include "Text.hpp"
#include "game/Addresses.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bsh {
namespace {

using blur::memoryAt;

/// Calls a function of the game and throws when it crashes; `what` is what it was doing.
template <class Callable>
void callGame(std::string_view what, Callable callable)
{
    if (Crash crash; !runGuarded(callable, crash))
        throw std::runtime_error(std::format("the game crashed while {} ({}). Take it out of the folder", what, crash.describe()));
}

// Data ---------------------------------------------------------------------------------------

/// One thing the game knows about: a car, a paint, a route... Packs refer to each other's records.
struct RecordHandle {
    std::uint16_t version;
    std::uint16_t definitions; ///< 0: only mentioned so far
    std::uint32_t references;
    void* data;
    std::uint32_t id;
    void* type;
};

struct Database {
    void* types;
    std::uint32_t room;
    std::uint32_t count;
    RecordHandle* handles;
    RecordHandle** sorted; ///< by id
};

/// How the game's reader reports what it doesn't like.
struct Messages {
    void(__cdecl* show)(const char** message, void* context);
    void* context;
};

void __cdecl keepMessage(const char** message, void* context)
{
    auto& kept = *static_cast<std::vector<std::string>*>(context);
    if (kept.size() < 200)
        kept.emplace_back(*message);
}

const RecordHandle* findRecord(const Database& database, std::uint32_t id)
{
    const std::span handles(database.sorted, database.count);
    const auto found = std::ranges::lower_bound(handles, id, {}, &RecordHandle::id);
    return found != handles.end() && (*found)->id == id ? *found : nullptr;
}

template <class T>
T valueAt(std::span<const char> data, std::size_t offset)
{
    if (offset > data.size() || data.size() - offset < sizeof(T))
        throw std::runtime_error("the file is cut off");
    T value;
    std::memcpy(&value, data.data() + offset, sizeof(T));
    return value;
}

/// An add-on adds. What the game brings along stays as it is.
void checkOnlyAdds(std::span<const char> pack, const Database& database)
{
    if (pack.size() < 0x48 || std::memcmp(pack.data(), "KSLF", 4) != 0)
        throw std::runtime_error("this is not a data pack of Blur");
    const auto first = valueAt<std::uint32_t>(pack, 0x28);
    const auto count = valueAt<std::uint32_t>(pack, 0x2C);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto id = valueAt<std::uint32_t>(pack, first + std::size_t{i} * 8);
        const bool definedHere = valueAt<std::uint16_t>(pack, first + std::size_t{i} * 8 + 6) != 0xFFFF;
        const RecordHandle* there = findRecord(database, id);
        if (definedHere && there != nullptr && there->definitions > 0)
            throw std::runtime_error(std::format("it brings record 0x{:08X}, which exists already (is the same one there twice?). Add-ons can only add", id));
    }
}

std::vector<AddOnCar> g_cars;

int carCount() { return memoryAt<int>(blur::address::kCarCount); }

/// New cars go to the end of the game's list.
void rememberCars(int first, const std::string& pack)
{
    const char* const* cars = memoryAt<const char* const*>(blur::address::kCars);
    for (int i = first; i < carCount(); ++i)
        g_cars.push_back({*reinterpret_cast<const int*>(cars[i] + blur::address::kCarNumberOffset), pack});
}

void loadPack(const std::string& file, std::vector<char> pack, Database& database)
{
    checkOnlyAdds(pack, database);

    const std::uint32_t records = database.count;
    const int cars = carCount();
    std::vector<std::string> said;
    Messages messages{&keepMessage, &said};
    const void* loaded = nullptr;
    callGame("reading it", [&] {
        loaded = reinterpret_cast<const void*(__cdecl*)(Database*, char*, std::size_t, Messages*)>(blur::address::kLoadPack)(
            &database, pack.data(), pack.size(), &messages);
    });
    if (loaded == nullptr)
        throw std::runtime_error("the game refused it: " + (said.empty() ? "no reason given" : said.back()));
    rememberCars(cars, std::filesystem::path(file).stem().string());
    info("Add-on {}: {} new record{}, {} new car{}.", file, database.count - records, database.count - records == 1 ? "" : "s", carCount() - cars,
         carCount() - cars == 1 ? "" : "s");
}

// Files --------------------------------------------------------------------------------------

/// A path as the game's file system wants it.
struct GamePath {
    bool asWritten = true; ///< the game still has to change / to \ and capitals to small letters
    char text[260] = {};

    explicit GamePath(const std::string& path)
    {
        if (path.size() >= sizeof(text))
            throw std::runtime_error("the path of its folder is too long");
        path.copy(text, path.size());
    }
};

/// What is in an add-on. Its files can lie in a folder or in an archive.
struct Contents {
    std::vector<std::string> folders; ///< models, ui...
    std::vector<std::string> files;   ///< chiron.bin, models\vehicles\chiron.model...
};

/// As with scripts, a name that starts with _ is switched off.
bool switchedOn(const std::filesystem::path& path) { return !path.filename().string().starts_with('_'); }

Contents contentsOf(const std::filesystem::path& folder)
{
    Contents contents;
    std::error_code ignored;
    for (std::filesystem::recursive_directory_iterator entry(folder, ignored), end; entry != end; entry.increment(ignored)) {
        const bool isFolder = entry->is_directory(ignored);
        const std::string path = entry->path().lexically_relative(folder).string();
        if (!switchedOn(entry->path()))
            entry.disable_recursion_pending();
        else if (!isFolder)
            contents.files.push_back(path);
        else if (entry.depth() == 0)
            contents.folders.push_back(path);
    }
    std::ranges::sort(contents.folders);
    std::ranges::sort(contents.files);
    return contents;
}

Contents contentsOf(const PakFile& archive)
{
    Contents contents;
    for (const PakFile::Entry& entry : archive.entries()) { // sorted by path
        contents.files.push_back(entry.path);
        const std::size_t end = entry.path.find('\\');
        if (end != std::string::npos && (contents.folders.empty() || contents.folders.back() != entry.path.substr(0, end)))
            contents.folders.push_back(entry.path.substr(0, end));
    }
    return contents;
}

/// Whether a file lies in this folder and has this ending.
bool isKind(const std::filesystem::path& file, std::string_view folder, std::string_view ending)
{
    return compareNoCase(file.parent_path().string(), folder) == 0 && compareNoCase(file.extension().string(), ending) == 0;
}

/// Lets the game open files in an archive. It stays open until the game ends.
void* openArchive(const std::filesystem::path& file)
{
    struct Settings {
        int thread = -1, order = 0;
        bool a = true, b = true, otherWayRound = false; ///< numbers as on the Xbox 360
    } const settings; // as for the game's own cache\root.pak
    void* disk = memoryAt<void*>(blur::address::kDisk);
    if (disk == nullptr)
        throw std::runtime_error("the game has no file system yet");
    const GamePath path(file.string());
    void* archive = nullptr;
    callGame("opening it", [&] {
        constexpr const void* kNoSignature = nullptr; // root.pak has none either
        archive = reinterpret_cast<void*(__cdecl*)(void*, const GamePath*, const void*, const Settings*)>(blur::address::kOpenArchive)(disk, &path, kNoSignature,
                                                                                                                                       &settings);
    });
    if (archive == nullptr)
        throw std::runtime_error("the game can't open it");
    return archive;
}

/// Lets the game find the files in a folder of an add-on: its models\a.model is then /models/a.model. The game looks
/// here before it looks into its own archives. `reader` is what opens the files, `place` the folder for that.
void addFolder(const std::string& folder, void* reader, const GamePath& place, const std::string& label)
{
    void* files = memoryAt<void*>(blur::address::kFileSystem);
    if (files == nullptr || reader == nullptr)
        throw std::runtime_error("the game has no file system yet");
    const GamePath inGame("/" + folder + "/");
    constexpr unsigned kIfItExists = 1; // otherwise the game looks in the next place
    callGame("adding its files", [&] {
        reinterpret_cast<void(__thiscall*)(void*, const GamePath*, void*, const GamePath*, unsigned, int, const char*)>(blur::address::kAddPlace)(
            files, &inGame, reader, &place, kIfItExists, 0, label.c_str());
    });
}

/// Does something for an add-on. When it goes wrong, the others still get their turn.
template <class Action>
void attempt(const std::string& addOn, Action action)
{
    try {
        action();
    } catch (const std::exception& error) {
        failure("Add-on {}: {}.", addOn, error.what());
    }
}

// Files the game has to be told about ------------------------------------------------------------

/// The game tells 8 files with pictures apart. It has 3 of its own at the same time.
constexpr int kMostPictures = 5;
/// The game counts its own tables of texts from 0.
constexpr int kFirstTextTable = 1000;

struct ListedFile {
    std::string addOn;
    GamePath path;
};
std::vector<ListedFile> g_bankLists;
std::vector<ListedFile> g_pictures; ///< not in the menus yet
std::vector<ListedFile> g_texts;
int g_textsLength = 0; ///< of the game's list, after the add-ons' texts were added

/// The game finds a file by its name, but it only looks for its own pictures, texts and lists of sound banks.
/// So those of an add-on have to be put on its lists: ui\data\*.bpr, loc\*.loc and audio\*.wbl.
void rememberFile(const std::string& addOn, std::filesystem::path file)
{
    if (isKind(file, "audio", ".wbl"))
        g_bankLists.push_back({addOn, GamePath(file.string())});
    else if (isKind(file, "loc", ".loc"))
        g_texts.push_back({addOn, GamePath(file.string())});
    else if (isKind(file, "ui\\data", ".bpr") && compareNoCase(file.filename().string().substr(0, 3), "ui_") != 0) // the game looks for its ui_common itself
        g_pictures.push_back({addOn, GamePath(file.replace_extension().string())});
}

void addPictures(const ListedFile& file)
{
    static int count = 0;
    if (count == kMostPictures)
        throw std::runtime_error(std::format("its pictures are missing, the game has only room for those of {} add-ons", kMostPictures));
    signed char place = -1;
    callGame("reading its pictures", [&] {
        place = reinterpret_cast<signed char(__thiscall*)(std::uintptr_t, const GamePath*)>(blur::address::kAddPictures)(blur::address::kPictures, &file.path);
    });
    if (place < 0)
        throw std::runtime_error("the game can't read its pictures");
    ++count;
}

void addTexts(const ListedFile& file, int table)
{
    callGame("reading its texts", [&] {
        const char* language = reinterpret_cast<const char*(__thiscall*)(std::uintptr_t)>(blur::address::kLanguageName)(blur::address::kLanguage);
        reinterpret_cast<void(__thiscall*)(std::uintptr_t, const GamePath*, const char*, int, int)>(blur::address::kAddTexts)(
            blur::address::kTexts, &file.path, language, 0, table);
    });
}

// The add-ons ----------------------------------------------------------------------------------

/// Brings an add-on into the game. `reader` opens its files, `where` is what it wants in front of their paths, and
/// `read` gives the contents of one.
template <class Read>
void load(const std::string& addOn, const Contents& contents, void* reader, const std::string& where, Read read, Database& database)
{
    // All of it or nothing: with the same car there twice, one would get the 3D model of the other.
    std::vector<std::pair<std::string, std::vector<char>>> packs;
    for (const std::string& file : contents.files)
        if (isKind(file, "", ".bin")) {
            packs.emplace_back(file, read(file));
            checkOnlyAdds(packs.back().second, database);
        }

    std::string names;
    for (const std::string& folder : contents.folders) {
        if (compareNoCase(folder, "gamedata") == 0) { // the game checks the signature of these
            warning("Add-on {}: its folder gamedata is left out, the game's own data stays as it is.", addOn);
            continue;
        }
        attempt(addOn, [&] {
            addFolder(folder, reader, GamePath(where + folder + "\\"), "add-on " + addOn);
            names += (names.empty() ? "" : ", ") + folder;
        });
    }
    if (!names.empty())
        info("Add-on {}: its own files in {}.", addOn, names);
    if (std::ranges::any_of(contents.folders, [](const std::string& folder) { return compareNoCase(folder, "audio") == 0; }))
        callGame("getting ready for its sounds", [] { reinterpret_cast<bool(__cdecl*)()>(blur::address::kMakeSoundList)(); });
    for (auto& [file, pack] : packs)
        attempt(addOn, [&] { loadPack(file, std::move(pack), database); });
    for (const std::string& file : contents.files)
        attempt(addOn, [&] { rememberFile(addOn, file); });
}

std::vector<char> contentOf(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot open it");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void loadFolder(const std::filesystem::path& folder, Database& database)
{
    load(folder.filename().string(), contentsOf(folder), memoryAt<void*>(blur::address::kDisk), folder.string() + "\\",
         [&](const std::string& file) { return contentOf(folder / file); }, database);
}

void loadArchive(const std::filesystem::path& file, Database& database)
{
    PakFile archive(file);
    load(file.filename().string(), contentsOf(archive), openArchive(file), "\\",
         [&](const std::string& path) { return archive.read(*std::ranges::find(archive.entries(), path, &PakFile::Entry::path)); }, database);
}

} // namespace

const std::vector<AddOnCar>& addOnCars() { return g_cars; }

void loadAddOns(const std::filesystem::path& folder)
{
    std::vector<std::filesystem::path> places;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ignored)) {
        const std::string ending = entry.path().extension().string();
        if (switchedOn(entry.path()) && (entry.is_directory(ignored) || compareNoCase(ending, ".pak") == 0 || compareNoCase(ending, ".bin") == 0))
            places.push_back(entry.path());
    }
    if (places.empty())
        return;

    const char* game = memoryAt<const char*>(blur::address::kGame);
    Database* database = game != nullptr ? *reinterpret_cast<Database* const*>(game + blur::address::kDatabaseOffset) : nullptr;
    if (database == nullptr) {
        failure("Add-ons can't be loaded: the game has no database yet.");
        return;
    }
    std::ranges::sort(places);
    for (const std::filesystem::path& place : places)
        attempt(place.filename().string(), [&] {
            if (std::filesystem::is_directory(place))
                loadFolder(place, *database);
            else if (compareNoCase(place.extension().string(), ".bin") == 0)
                loadPack(place.filename().string(), contentOf(place), *database);
            else if (std::filesystem::is_directory(folder / place.stem()))
                info("Add-on {}: left out, its folder is there too.", place.filename().string());
            else
                loadArchive(place, *database);
        });
}

void addBankLists(void* lists)
{
    for (const ListedFile& file : g_bankLists)
        attempt(file.addOn, [&] {
            bool read = false;
            callGame("reading its list of sound banks", [&] {
                read = reinterpret_cast<bool(__thiscall*)(void*, const GamePath*)>(blur::address::kReadBankList)(lists, &file.path);
            });
            if (!read)
                throw std::runtime_error("the game can't read its list of sound banks");
        });
}

void updateMenus()
{
    // Not before the game has added its own: the very first picture on the list is its "no picture".
    if (!g_pictures.empty() && memoryAt<int>(blur::address::kPictures + blur::address::kPicturesLengthOffset) > 0)
        for (const ListedFile& file : std::exchange(g_pictures, {}))
            attempt(file.addOn, [&] { addPictures(file); });

    const int& length = memoryAt<int>(blur::address::kTexts + blur::address::kTextsLengthOffset);
    if (!g_texts.empty() && length > 0 && length != g_textsLength) {
        for (std::size_t i = 0; i < g_texts.size(); ++i)
            attempt(g_texts[i].addOn, [&] { addTexts(g_texts[i], kFirstTextTable + static_cast<int>(i)); });
        g_textsLength = length;
    }
}

} // namespace bsh
