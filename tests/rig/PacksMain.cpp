// blur_packs: tries add-ons with the game's own code, without starting the game.
//
// It makes the database and the file system the game has, reads the game's data packs ("Flask" files)
// in the order of their names, brings in the add-ons the way the plugin does, and then asks the game
// for the new cars and for the files of the add-ons. tests/packs.py prepares everything and starts it.
//
//   blur_packs <Blur.exe> <folder with the game's packs> <folder with add-ons>
//
// For add-ons that are one file (.pak), it also has the game read every file in them. For add-ons with
// sounds, it goes on to what the game does when it starts its sound, and has it load every sound.

#include "BlurImage.hpp"
#include "GameFiles.hpp"
#include "GameUi.hpp"

#include "AddOns.hpp"
#include "Log.hpp"
#include "PakFile.hpp"
#include "Text.hpp"
#include "game/Addresses.hpp"
#include "game/Lua.hpp"

#include <windows.h>

#include <MinHook.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// Addresses in Blur.exe.
constexpr std::uintptr_t kGame = 0x011AA04C;            // here stands the game object
constexpr std::uintptr_t kCreateDatabase = 0x0042E070;  // Game::, room for 15,000 records
constexpr std::uintptr_t kDatabaseOffset = 0xCA0;       // in the game object
constexpr std::uintptr_t kLoadPack = 0x020C79B9;        // (database, data, size, messages) -> pack
constexpr std::uintptr_t kVehicleCount = 0x01222144;    // all AmaxVehicle objects there are
constexpr std::uintptr_t kVehicles = 0x0122213C;
constexpr std::uintptr_t kVehicleList = 0x01222130;     // the object both belong to
constexpr std::uintptr_t kFindVehicle = 0x004809E0;     // VehicleList::, by number
constexpr std::uintptr_t kAllLists = 0x01222100;
constexpr std::uintptr_t kSortLists = 0x00BA5EB0;       // the game does this after loading its packs
constexpr std::uintptr_t kCreateFileSystem = 0x00CB1610;
constexpr std::uintptr_t kUseFileSystem = 0x004FDA40;   // (file system): for everything that reads files
constexpr std::uintptr_t kFindFile = 0x00CB4BC0;        // FileSystem::, (path on the disk, list, path in the game, to write)
constexpr std::uintptr_t kReadFile = 0x00402F50;        // File::, (to, size)
constexpr std::uintptr_t kSoundList = 0x0113FABC;       // here stands the list of all sounds of cars and so on
constexpr std::uintptr_t kPrepareSounds = 0x00549AE0;   // SoundList::
constexpr std::uintptr_t kNoteSoundFiles = 0x00549CD0;  // SoundList::, (folder): which files each sound needs
constexpr std::uintptr_t kCreateBanks = 0x0054BC90;     // the object that loads sound banks

struct Database {
    void* types;
    std::uint32_t room;
    std::uint32_t count;
};

/// What the loader calls when something is wrong with a pack.
struct Messages {
    void(__cdecl* show)(const char** message, void* context);
    void* context;
};

void __cdecl showMessage(const char** message, void*) { std::printf("      the game says: %s\n", *message); }

/// A path as the game's file system wants it.
struct GamePath {
    bool asWritten = true;
    char text[260] = {};

    explicit GamePath(const std::string& path) { path.copy(text, sizeof(text) - 1); }
};

template <class T>
T& at(std::uintptr_t address)
{
    return *reinterpret_cast<T*>(address);
}

/// A text in the game's memory: short ones stand in it, for longer ones their address.
struct GameText {
    char bytes[16];

    const char* get() const { return bytes[15] != 0 ? *reinterpret_cast<const char* const*>(bytes) : bytes; }
};

template <class T>
struct GameList {
    const T* items;
    int room;
    int count;

    std::span<const T> all() const { return {items, static_cast<std::size_t>(count)}; }
};

/// What the game knows about the sound of a car.
struct CarSound {
    GameText name;
    std::uint32_t wiring[2];
    std::uint32_t id;
    GameList<GameText> graphs;
    GameList<GameText> banks;
};

struct SoundHandle {
    struct Record {
        std::uint16_t version, definitions;
        std::uint32_t references;
        const char* data;
    }* record;
    std::uint16_t version, offset;
};

/// How the graphs of a sound are wired together, as the game has it in memory. It numbers the parts in the lists,
/// and a connection knows its ends by their numbers: so what it points at has to be in those lists.
struct Wiring {
    template <class T>
    struct Items {
        const T* items;
        int count;

        std::span<const T> all() const { return {items, static_cast<std::size_t>(count)}; }
        bool has(const T* item) const { return item >= items && item < items + count; }
    };
    struct Object {
        int number;
        std::uint32_t graph[2];
    };
    struct Instance {
        int number;
        const char* name;
        const Object* object;
    };
    struct Connector {
        int number;
        const Instance* instance;
        const char* component;
    };
    struct Connection {
        const Connector* from;
        const Connector* to;
    };

    std::uint32_t other[2];
    const char* name;
    std::uint32_t group[2];
    Items<Object> objects;
    std::uint32_t unused[3];
    Items<Instance> instances;
    Items<Connector> outputs;
    Items<Connector> inputs;
    Items<Connection> connections;

    bool good() const
    {
        const auto known = [this](const Connector& connector) { return instances.has(connector.instance); };
        return std::ranges::all_of(instances.all(), [this](const Instance& instance) { return objects.has(instance.object); })
            && std::ranges::all_of(outputs.all(), known) && std::ranges::all_of(inputs.all(), known)
            && std::ranges::all_of(connections.all(), [this](const Connection& connection) { return outputs.has(connection.from) && inputs.has(connection.to); });
    }
};
static_assert(sizeof(Wiring) == 0x48);

/// The file on the disk the game takes for a path of its own, or nothing when it doesn't find one.
std::string whereGameLooks(void* files, const std::string& path)
{
    GamePath name(path);
    GamePath place("");
    int list = 0;
    const void* found = reinterpret_cast<const void*(__thiscall*)(void*, GamePath*, int*, GamePath*, int)>(kFindFile)(files, &place, &list, &name, 0);
    return found != nullptr ? place.text : "";
}

/// Has the game open and read a file.
std::vector<char> readInGame(void* files, const std::string& path)
{
    struct Settings {
        int thread = -1, order = 0;
        bool a = true, b = true, otherWayRound = false;
    } const settings;
    const auto methodsOf = [](void* object) { return *static_cast<std::uintptr_t**>(object); };
    const GamePath name(path);
    void* file = reinterpret_cast<void*(__thiscall*)(void*, const GamePath*, int, const Settings*)>(methodsOf(files)[0])(files, &name, 1, &settings);
    if (file == nullptr)
        return {};
    std::vector<char> data(static_cast<std::size_t>(reinterpret_cast<std::uint64_t(__thiscall*)(void*)>(methodsOf(file)[10])(file)));
    const bool good = reinterpret_cast<bool(__thiscall*)(void*, char*, std::size_t)>(kReadFile)(file, data.data(), data.size());
    reinterpret_cast<void(__thiscall*)(void*, int)>(methodsOf(file)[0])(file, 1); // delete
    return good ? data : std::vector<char>();
}

std::string contentOf(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// Asks the game for every file in the folders of an add-on. Returns how many it doesn't find there.
int checkFiles(void* files, const std::filesystem::path& addOn)
{
    int wrong = 0;
    for (const auto& folder : std::filesystem::directory_iterator(addOn)) {
        if (!folder.is_directory())
            continue;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
            if (!entry.is_regular_file())
                continue;
            const std::string path = "/" + std::filesystem::relative(entry.path(), addOn).generic_string();
            const std::string place = whereGameLooks(files, path);
            const bool good = bsh::compareNoCase(place, std::filesystem::path(entry.path()).make_preferred().string()) == 0;
            std::printf("%s  %s is %s\n", good ? "ok  " : "FAIL", path.c_str(), place.empty() ? "nowhere" : place.c_str());
            wrong += good ? 0 : 1;
        }
    }
    return wrong;
}

/// The same for an add-on that is one file. The game has to find its files, and to read the same as the plugin.
int checkArchive(void* files, const std::filesystem::path& addOn)
{
    int wrong = 0;
    bsh::PakFile archive(addOn);
    for (const bsh::PakFile::Entry& entry : archive.entries()) {
        if (entry.path.find('\\') == std::string::npos)
            continue; // a data pack, for the plugin
        const std::string place = whereGameLooks(files, "/" + entry.path);
        const bool found = place == "\\" + entry.path;
        const bool good = found && readInGame(files, "/" + entry.path) == archive.read(entry);
        std::printf("%s  /%s is %s%s\n", good ? "ok  " : "FAIL", entry.path.c_str(), found ? "in " : "not in ", addOn.filename().string().c_str());
        wrong += good ? 0 : 1;
    }
    return wrong;
}

/// Has the game read all data packs in a folder, in the order of their names.
int loadPacks(const std::filesystem::path& folder, Database* database)
{
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.path().extension() == ".bin" || entry.path().extension() == ".xt")
            files.push_back(entry.path());
    std::ranges::sort(files);
    int failures = 0;
    for (const auto& file : files) {
        const std::string content = contentOf(file);
        // The game keeps pointers into what it has read? It copies everything, but be on the safe side.
        auto* data = new std::vector<std::uint32_t>(content.size() / 4 + 1);
        std::copy(content.begin(), content.end(), reinterpret_cast<char*>(data->data()));

        const std::uint32_t before = database->count;
        const int cars = at<int>(kVehicleCount);
        Messages messages{&showMessage, nullptr};
        const void* pack = reinterpret_cast<const void*(__cdecl*)(Database*, void*, std::size_t, Messages*)>(kLoadPack)(
            database, data->data(), content.size(), &messages);
        failures += pack == nullptr;
        std::printf("%s  %-40s records %5u -> %5u   cars %2d -> %2d\n", pack != nullptr ? "ok  " : "FAIL", file.filename().string().c_str(),
                    before, database->count, cars, at<int>(kVehicleCount));
    }
    return failures;
}

/// Lets the game find the files in a folder on the disk as if they were in its archives.
void addPlace(void* files, const std::string& inGame, const std::string& folder)
{
    const GamePath name(inGame), place(folder);
    reinterpret_cast<void(__thiscall*)(void*, const GamePath*, void*, const GamePath*, unsigned, int, const char*)>(blur::address::kAddPlace)(
        files, &name, at<void*>(blur::address::kDisk), &place, 1, 0, "test");
}

bool(__fastcall* g_readBankLists)(void*, void*, const void*) = nullptr;

/// The same as in Plugin.cpp.
bool __fastcall onReadBankLists(void* lists, void* unused, const void* folder)
{
    const bool result = g_readBankLists(lists, unused, folder);
    bsh::addBankLists(lists);
    return result;
}

/// Has the game start its sound, up to where it would open the sound card, and load the sounds that sounds.txt
/// names: a bank and a sound in it on every line. `folder` has the game's own files for that.
int checkSounds(void* files, Database* database, const std::filesystem::path& folder)
{
    void* target = reinterpret_cast<void*>(blur::address::kReadBankLists);
    if (MH_Initialize() != MH_OK || MH_CreateHook(target, &onReadBankLists, reinterpret_cast<void**>(&g_readBankLists)) != MH_OK || MH_EnableHook(target) != MH_OK)
        throw std::runtime_error("the game's list of sound banks can't be hooked");
    void* list = at<void*>(kSoundList);
    if (list == nullptr)
        throw std::runtime_error("the plugin hasn't got the game ready for the sounds of add-ons");
    const auto& sounds = at<const GameList<SoundHandle>>(reinterpret_cast<std::uintptr_t>(list) + 0x24);
    const int fromAddOns = sounds.count;
    reinterpret_cast<bool(__cdecl*)()>(blur::address::kMakeSoundList)(); // nothing happens now
    int failures = loadPacks(folder, database);
    reinterpret_cast<void(__thiscall*)(void*)>(kPrepareSounds)(list);
    const GamePath audio("audio\\");
    reinterpret_cast<bool(__thiscall*)(void*, const GamePath*)>(kNoteSoundFiles)(list, &audio);

    int wired = 0;
    for (const SoundHandle& handle : at<const GameList<SoundHandle>>(reinterpret_cast<std::uintptr_t>(list) + 0x18).all()) {
        const auto& wiring = *reinterpret_cast<const Wiring*>(handle.record->data + handle.offset);
        if (wiring.good()) {
            ++wired;
            continue;
        }
        std::printf("FAIL  the wiring \"%s\" has connections that lead nowhere, so it plays nothing\n", wiring.name);
        ++failures;
    }
    std::printf("\nok    %d wirings of sounds are connected\n", wired);

    std::printf("\n%d sounds of cars and so on, %d of them from add-ons\n", sounds.count, fromAddOns);
    for (const SoundHandle& handle : sounds.all().first(static_cast<std::size_t>(fromAddOns))) {
        const auto& sound = *reinterpret_cast<const CarSound*>(handle.record->data + handle.offset);
        std::printf("\n%s  the sound \"%s\" needs %d graphs and %d banks\n", sound.graphs.count > 0 && sound.banks.count > 0 ? "ok  " : "FAIL", sound.name.get(),
                    sound.graphs.count, sound.banks.count);
        failures += sound.graphs.count == 0 || sound.banks.count == 0;
        const auto check = [&](const std::string& path) {
            const std::string place = whereGameLooks(files, path);
            failures += place.empty();
            std::printf("%s    %s is %s\n", place.empty() ? "FAIL" : "ok  ", path.c_str(), place.empty() ? "nowhere" : place.c_str());
        };
        for (const GameText& graph : sound.graphs.all())
            check(std::string("/audio/dat/") + graph.get());
        for (const GameText& bank : sound.banks.all())
            check(std::string("/audio/") + bank.get());
    }

    void* banks = reinterpret_cast<void*(__cdecl*)()>(kCreateBanks)();
    const auto method = [banks](int number) { return (*static_cast<std::uintptr_t**>(banks))[number]; };
    reinterpret_cast<void(__thiscall*)(void*, const GamePath*)>(method(9))(banks, &audio);
    std::ifstream wanted(folder.parent_path() / "sounds.txt");
    int good = 0;
    for (std::string bank, name; std::getline(wanted, bank, '\t') && std::getline(wanted, name);) {
        std::uint32_t number = 0;
        bool streamed = false;
        const int result = reinterpret_cast<int(__thiscall*)(void*, const char*, const char*, std::uint32_t*, bool*)>(method(2))(banks, bank.c_str(), name.c_str(), &number, &streamed);
        good += result == 0 && number != 0;
        if (result != 0 || number == 0) {
            std::printf("FAIL  the game finds no sound \"%s\" in %s.baf (%d)\n", name.c_str(), bank.c_str(), result);
            ++failures;
        }
    }
    std::printf("\nok    the game finds %d sounds in their banks\n", good);
    return failures;
}

/// Runs a line of Lua in the game's own interpreter and returns the text it gives.
std::string ask(void* ui, const std::string& code)
{
    auto* L = at<lua::State*>(reinterpret_cast<std::uintptr_t>(ui) + 0x2790);
    if (lua::loadbuffer(L, code.data(), code.size(), "=question") != 0 || lua::pcall(L, 0, 1, 0) != 0)
        return std::string("error: ") + (lua::tostring(L, -1) != nullptr ? lua::tostring(L, -1) : "?");
    const char* text = lua::tostring(L, -1);
    const std::string answer = text != nullptr ? text : "nil";
    lua::settop(L, 0);
    return answer;
}

int run(const std::filesystem::path& folder, const std::filesystem::path& addOns)
{
    static char game[0xD00] = {};
    at<char*>(kGame) = game;
    void* ui = rig::createGameUi();
    reinterpret_cast<void(__thiscall*)(void*)>(kCreateDatabase)(game);
    auto* database = *reinterpret_cast<Database**>(game + kDatabaseOffset);
    if (database == nullptr)
        throw std::runtime_error("the game made no database");
    std::printf("database with room for %u records\n", database->room);
    void* fileSystem = reinterpret_cast<void*(__cdecl*)()>(kCreateFileSystem)();
    reinterpret_cast<void(__cdecl*)(void*)>(kUseFileSystem)(fileSystem);
    rig::readFilesFromMemory(at<void*>(blur::address::kDisk));

    if (std::filesystem::exists(folder / "audio"))
        addPlace(fileSystem, "/audio/", (folder / "audio").string() + "\\");
    int failures = loadPacks(folder, database);
    bsh::loadAddOns(addOns); // the plugin's part
    std::vector<bsh::LogLine> said;
    std::uint64_t revision = 0;
    bsh::log().update(said, revision);
    for (const bsh::LogLine& line : said)
        std::printf("plugin: %s\n", line.text.c_str());

    std::printf("\n");
    reinterpret_cast<void(__thiscall*)(void*)>(kSortLists)(reinterpret_cast<void*>(kAllLists));
    for (const bsh::AddOnCar& car : bsh::addOnCars()) {
        const void* found = reinterpret_cast<void*(__thiscall*)(void*, int)>(kFindVehicle)(reinterpret_cast<void*>(kVehicleList), car.number);
        failures += found == nullptr;
        std::printf("%s  the game finds car %d of \"%s\"\n", found != nullptr ? "ok  " : "FAIL", car.number, car.pack.c_str());
        std::printf("      %s\n", ask(ui, std::format("local words = {{}} for key, value in pairs(GameData.GetVehicle({0})) do words[#words + 1] = key .. ' = ' .. tostring(value) end "
                                                     "table.sort(words) return table.concat(words, ', ')", car.number)).c_str());
    }
    for (const auto& addOn : std::filesystem::directory_iterator(addOns)) {
        if (addOn.is_directory())
            failures += checkFiles(fileSystem, addOn);
        else if (addOn.path().extension() == ".pak" && !std::filesystem::is_directory(addOns / addOn.path().stem()))
            failures += checkArchive(fileSystem, addOn);
    }
    if (std::filesystem::exists(folder / "sound"))
        failures += checkSounds(fileSystem, database, folder / "sound");
    return failures == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 4) {
        std::puts("blur_packs <Blur.exe> <folder with the game's packs> <folder with add-ons>");
        return 2;
    }
    try {
        if (int exitCode = 0; rig::ranInFreshProcess(exitCode))
            return exitCode;
        rig::mapBlur(argv[1]);
        rig::resolveImports();
        std::printf("%d pieces of start-up code ran\n", rig::runAllInitialisers());
        rig::reportCrashes();
        const int result = run(argv[2], argv[3]);
        std::fflush(stdout);
        TerminateProcess(GetCurrentProcess(), static_cast<UINT>(result));
    } catch (const std::exception& error) {
        std::printf("error: %s\n", error.what());
    }
    return 1;
}
