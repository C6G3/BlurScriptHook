#include "GameFiles.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

namespace rig {
namespace {

// Addresses in Blur.exe.
constexpr std::uintptr_t kStartWork = 0x004FDDF0;   // (work, 0, 0, group, priority, values for it, their size)
constexpr std::uintptr_t kNewGroup = 0x004FE030;    // for waiting until all work is done
constexpr std::uintptr_t kDeleteGroup = 0x004FE250;
constexpr std::uintptr_t kUnpackBuffers = 0x0124BBB8;
constexpr std::uintptr_t kUnpackThreads = 0x0124BBF0;

/// An open file as the game knows it: the same virtual functions in the same order, and the first two values.
class File {
public:
    explicit File(std::vector<char> data) : m_at(data.data()), m_end(m_at + data.size()), m_data(std::move(data)) {}
    virtual ~File() = default;
    virtual bool isOpen() { return true; }
    virtual void* name(char* text) { return std::memset(text, 0, 16); } // an empty text of the game
    virtual bool isOtherWayRound() { return false; }                    // numbers as on the Xbox 360
    virtual int unknown4() { return 0; }
    virtual int unknown5() { return 0; }
    virtual void unknown6(int) {}
    virtual std::uint64_t place() { return static_cast<std::uint64_t>(m_at - m_data.data()); }
    virtual bool readOn(void*) { return false; } // asked for when everything up to m_end was read
    virtual bool writeOn() { return false; }
    virtual std::uint64_t size() { return m_data.size(); }
    virtual void goTo(std::uint64_t place) { m_at = m_data.data() + std::min<std::uint64_t>(place, m_data.size()); }

private:
    const char* m_at;
    const char* m_end;
    std::vector<char> m_data;
};

/// Disk::open. __fastcall with an unused second argument is how a free function can be called like a method.
File* __fastcall openFromMemory(void*, void*, const char* path, int, const void*)
{
    std::ifstream in(path + 1, std::ios::binary); // the first byte says whether the path is as somebody wrote it
    if (!in)
        return nullptr;
    return new File({std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
}

void __cdecl workNow(const std::uintptr_t* work, int, int, int, int, const void* values, std::size_t size)
{
    struct {
        std::uint32_t about[4];
        std::uint32_t values[12];
    } job{};
    std::memcpy(job.values, values, std::min(size, sizeof(job.values)));
    reinterpret_cast<void(__cdecl*)(void*)>(*work)(&job);
}

int __cdecl newGroup(int) { return 0; }
void __cdecl deleteGroup(void*) {}

/// Writes a jump over the start of a function of the game.
void replace(std::uintptr_t function, void* with)
{
    auto* code = reinterpret_cast<unsigned char*>(function);
    const auto distance = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(with) - (function + 5));
    code[0] = 0xE9;
    std::memcpy(code + 1, &distance, sizeof(distance));
}

} // namespace

void readFilesFromMemory(void* disk)
{
    static std::uintptr_t methods[16];
    auto*& table = *static_cast<std::uintptr_t**>(disk);
    std::copy_n(table, std::size(methods), methods);
    methods[0] = reinterpret_cast<std::uintptr_t>(&openFromMemory);
    table = methods;

    replace(kStartWork, &workNow);
    replace(kNewGroup, &newGroup);
    replace(kDeleteGroup, &deleteGroup);
    *reinterpret_cast<int*>(kUnpackBuffers) = 4;
    *reinterpret_cast<int*>(kUnpackThreads) = 1;
}

} // namespace rig
