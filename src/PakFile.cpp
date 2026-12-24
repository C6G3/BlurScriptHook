#include "PakFile.hpp"

#include "Guard.hpp"
#include "game/Addresses.hpp"

#include <algorithm>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string_view>

namespace bsh {
namespace {

constexpr std::uint32_t kMagic = 0x50414B32; // "2KAP"
constexpr std::uint16_t kPackedInBlocks = 4;
constexpr std::uint32_t kBlock = 0x10000;
constexpr std::uint32_t kAsItIs = 0xFFFFFFFF; ///< in place of a block's packed size: it isn't packed
constexpr std::string_view kNameKey = "VXo40j3@$%\\%`x";

struct Head {
    std::uint32_t magic, version, alignment, size;
    std::uint16_t flags, separator;
    std::uint32_t unknown[2];
    std::uint32_t made[2]; ///< a time
    std::uint32_t namesSize, tableSize;
};

struct Record {
    std::uint32_t hash, name, folder, size;
    std::uint64_t changed;
    std::int64_t place; ///< -1: a folder
    std::uint32_t checksum, packedSize;
};
static_assert(sizeof(Head) == 0x2C && sizeof(Record) == 40);

template <class T>
T valueAt(std::span<const char> data, std::size_t offset)
{
    if (offset > data.size() || data.size() - offset < sizeof(T))
        throw std::runtime_error("the archive is damaged");
    T value;
    std::memcpy(&value, data.data() + offset, sizeof(T));
    return value;
}

/// The game contains zlib 1.2.3. This is its z_stream.
struct Inflate {
    const char* in;
    std::uint32_t inLeft;
    std::uint32_t inTotal;
    char* out;
    std::uint32_t outLeft;
    std::uint32_t outTotal;
    void* others[8];
};
static_assert(sizeof(Inflate) == 56);

bool unpack(std::span<const char> packed, std::span<char> block)
{
    constexpr int kNoHeader = -15, kFinish = 4, kEnd = 1;
    Inflate work{};
    work.in = packed.data();
    work.inLeft = static_cast<std::uint32_t>(packed.size());
    work.out = block.data();
    work.outLeft = static_cast<std::uint32_t>(block.size());
    int result = 0;
    auto run = [&] {
        if (reinterpret_cast<int(__cdecl*)(Inflate*, int, const char*, int)>(blur::address::kInflateStart)(&work, kNoHeader, "1.2.3", sizeof(Inflate)) != 0)
            return;
        result = reinterpret_cast<int(__cdecl*)(Inflate*, int)>(blur::address::kInflate)(&work, kFinish);
        reinterpret_cast<int(__cdecl*)(Inflate*)>(blur::address::kInflateEnd)(&work);
    };
    Crash crash;
    return runGuarded(run, crash) && result == kEnd && work.outTotal == block.size();
}

} // namespace

PakFile::PakFile(const std::filesystem::path& file) : m_in(file, std::ios::binary | std::ios::ate)
{
    if (!m_in)
        throw std::runtime_error("cannot open it");
    m_length = static_cast<std::uint64_t>(m_in.tellg());

    const auto head = valueAt<Head>(bytes(0, std::min<std::uint64_t>(m_length, sizeof(Head))), 0);
    if (head.magic != kMagic || head.version != 2 || head.flags != kPackedInBlocks || head.alignment != 0x800)
        throw std::runtime_error("this is not an add-on made with tools/make_pak.py");

    // The names, then the table of files. Each starts at a multiple of the alignment and says how long it is.
    std::vector<char> names = bytes(head.alignment, head.namesSize);
    names.resize(std::min<std::size_t>(names.size(), std::size_t{4} + valueAt<std::uint32_t>(names, 0)));
    names.erase(names.begin(), names.begin() + 4);
    for (std::size_t i = 0; i < names.size(); ++i)
        names[i] ^= kNameKey[i % kNameKey.size()];
    names.push_back('\0');

    const std::vector<char> table = bytes(std::uint64_t{head.alignment} + head.namesSize, head.tableSize);
    const auto count = valueAt<std::uint32_t>(table, 0);
    if (valueAt<std::uint32_t>(table, 4) != std::uint64_t{count} * sizeof(Record))
        throw std::runtime_error("the archive is damaged");
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto record = valueAt<Record>(table, 8 + std::size_t{i} * sizeof(Record));
        if (record.place < 0)
            continue;
        if (record.name + std::uint64_t{1} >= names.size() || names[record.name] != '\\')
            throw std::runtime_error("the archive is damaged");
        m_entries.push_back({names.data() + record.name + 1, static_cast<std::uint64_t>(record.place) * head.alignment, record.size, record.packedSize});
    }
    std::ranges::sort(m_entries, {}, &Entry::path);
}

std::vector<char> PakFile::bytes(std::uint64_t place, std::uint64_t count)
{
    if (place > m_length || count > m_length - place)
        throw std::runtime_error("the archive is damaged");
    std::vector<char> data(static_cast<std::size_t>(count));
    m_in.seekg(static_cast<std::streamoff>(place));
    if (!m_in.read(data.data(), static_cast<std::streamsize>(data.size())))
        throw std::runtime_error("cannot read it");
    return data;
}

std::vector<char> PakFile::read(const Entry& entry)
{
    constexpr std::uint32_t kMost = 64 << 20; // data packs are much smaller
    const std::vector<char> packed = bytes(entry.place, entry.packedSize);
    if (entry.size > kMost || valueAt<std::uint32_t>(packed, 0) != kBlock)
        throw std::runtime_error(entry.path + " is damaged");
    std::vector<char> data(entry.size);
    std::size_t from = 4;
    for (std::size_t at = 0; at < data.size(); at += kBlock) {
        const std::span block(data.data() + at, std::min<std::size_t>(kBlock, data.size() - at));
        const auto said = valueAt<std::uint32_t>(packed, from);
        const std::uint32_t size = said == kAsItIs ? kBlock : said;
        from += 4;
        if (size > kBlock || packed.size() - from < size)
            throw std::runtime_error(entry.path + " is damaged");
        if (said == kAsItIs)
            std::memcpy(block.data(), packed.data() + from, block.size());
        else if (!unpack(std::span(packed).subspan(from, size), block))
            throw std::runtime_error(entry.path + " is damaged");
        from += size;
    }
    return data;
}

} // namespace bsh
