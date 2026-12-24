#pragma once
// Reads an archive of Blur (.pak) that tools/make_pak.py made: what is in it, and its data packs. Models,
// pictures and texts are read by the game itself.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace bsh {

class PakFile {
public:
    struct Entry {
        std::string path; ///< models\vehicles\chiron.model
        std::uint64_t place;
        std::uint32_t size;
        std::uint32_t packedSize;
    };

    /// Throws std::runtime_error when it isn't such an archive.
    explicit PakFile(const std::filesystem::path& file);

    [[nodiscard]] const std::vector<Entry>& entries() const { return m_entries; }
    [[nodiscard]] std::vector<char> read(const Entry& entry);

private:
    [[nodiscard]] std::vector<char> bytes(std::uint64_t place, std::uint64_t count);

    std::ifstream m_in;
    std::uint64_t m_length = 0;
    std::vector<Entry> m_entries;
};

} // namespace bsh
