#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

using Bytes = std::vector<std::uint8_t>;

struct Asset {
    Bytes bytes;
    bool modded;
};

// Read a decoded loose override, or the SD0 entry at the same retail AFS index.
Asset load_asset(const std::filesystem::path& archive, const std::filesystem::path& mods, unsigned index);

struct Atlas {
    unsigned width, height;
    Bytes rgba;
};

std::vector<Atlas> read_font(const Bytes& fig);
std::vector<Atlas> read_title_pack(const Bytes& pack);
struct ArchiveEntry { uint32_t offset, size; };
ArchiveEntry archive_entry(const std::filesystem::path& archive, unsigned index);
Atlas read_merged_picture(const Bytes& data, unsigned member);
Atlas read_picture(const Bytes& data, bool merged);
