#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using ArchiveOffset = std::uint64_t;

struct BsaHeaderInfo
{
    std::uint32_t version;
    std::uint32_t folderRecordOffset;
    std::uint32_t archiveFlags;
    std::uint32_t directoryCount;
    std::uint32_t fileCount;
    std::uint32_t directoryNamesLength;
    std::uint32_t fileNamesLength;
    std::uint16_t contentFlags;
};

struct BsaFileEntry
{
    std::string path;
    std::uint32_t storedSize;
    // Widen the 32-bit BSA offset when decoded so file arithmetic stays pointer-width independent.
    ArchiveOffset dataOffset;
    bool compressed;
    std::uint64_t nameHash = 0;
};

static_assert(sizeof(ArchiveOffset) == 8, "Runtime archive offsets must stay 64-bit");
static_assert(sizeof(decltype(BsaFileEntry::storedSize)) == 4,
              "BSA stored size must fit the 32-bit on-disk field");

struct BsaReadResult
{
    bool valid = false;
    std::vector<std::uint8_t> bytes;
    std::string error;
};

struct BsaHeaderResult
{
    bool valid = false;
    BsaHeaderInfo info{};
    std::string error;
};

// Parse the fixed 36-byte Bethesda archive header; archiveSize validates declared tables.
BsaHeaderResult parse_bsa_header(const std::uint8_t* bytes, std::size_t byteCount, std::uint64_t archiveSize);

struct BsaArchiveResult
{
    struct Directory
    {
        std::string name;
        std::uint64_t nameHash;
        std::size_t firstFile;
        std::size_t fileCount;
    };
    bool valid = false;
    BsaHeaderInfo info{};
    std::vector<BsaFileEntry> files;
    std::vector<Directory> directories;
    std::string error;
};

BsaArchiveResult index_bsa_archive(const std::string& path);
const BsaFileEntry* find_bsa_entry(const BsaArchiveResult& archive, std::string_view path);
BsaReadResult read_bsa_entry(const std::string& archivePath, const BsaHeaderInfo& info, const BsaFileEntry& entry);
