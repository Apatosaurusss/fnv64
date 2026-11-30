#include "bsa_header.hpp"
#include "bsa_hash.hpp"
#include "read_only_file.hpp"
#include "zlib_decode.hpp"

#include <algorithm>
#include <array>
#include <filesystem>

namespace
{
constexpr std::uint32_t kDirectoryNamesFlag = 0x01;
constexpr std::uint32_t kFileNamesFlag = 0x02;
constexpr std::uint32_t kCompressedByDefault = 0x04;
constexpr std::uint32_t kCompressionToggle = 0x40000000;
constexpr std::uint64_t kRecordSize = 0x10;

std::uint32_t read_u32(const std::uint8_t* bytes, std::size_t offset)
{
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

} // namespace

BsaArchiveResult index_bsa_archive(const std::string& path)
{
    BsaArchiveResult result;
    ReadOnlyFile input(std::filesystem::u8path(path));
    if (!input)
    {
        result.error = "Cannot open BSA archive";
        return result;
    }
    const auto fileSize = input.size();

    std::array<std::uint8_t, 36> headerBytes{};
    if (!input.read_exact(headerBytes.data(), headerBytes.size()))
    {
        result.error = "Truncated BSA header";
        return result;
    }
    const auto header = parse_bsa_header(headerBytes.data(), headerBytes.size(), fileSize);
    if (!header.valid)
    {
        result.error = header.error;
        return result;
    }
    result.info = header.info;

    const auto tableStart = static_cast<std::uint64_t>(result.info.folderRecordOffset);
    const auto tableBytes = static_cast<std::uint64_t>(result.info.directoryCount) * kRecordSize;
    if (tableStart > fileSize || tableBytes > fileSize - tableStart)
    {
        result.error = "BSA folder table exceeds archive size";
        return result;
    }

    struct FolderRecord
    {
        std::uint32_t count;
        std::uint32_t dataOffset;
        std::uint64_t nameHash;
    };
    std::vector<FolderRecord> folders;
    folders.reserve(result.info.directoryCount);
    if (!input.seek(tableStart))
    {
        result.error = "Cannot seek to BSA folder table";
        return result;
    }
    for (std::uint32_t i = 0; i < result.info.directoryCount; ++i)
    {
        std::array<std::uint8_t, 16> record{};
        if (!input.read_exact(record.data(), record.size()))
        {
            result.error = "Truncated BSA folder table";
            return result;
        }
        const auto hash = std::uint64_t{read_u32(record.data(), 0)} |
                          (std::uint64_t{read_u32(record.data(), 4)} << 32);
        folders.push_back({read_u32(record.data(), 8), read_u32(record.data(), 12), hash});
    }

    result.directories.reserve(folders.size());
    std::vector<std::vector<std::uint8_t>> fileRecords(folders.size());
    std::uint64_t totalFiles = 0;
    std::uint64_t fileNameTableOffset = tableStart + tableBytes;
    for (std::size_t i = 0; i < folders.size(); ++i)
    {
        // v103/v104 folder offsets include the filename table length in their base.
        if (folders[i].dataOffset < result.info.fileNamesLength)
        {
            result.error = "Invalid BSA folder data offset";
            return result;
        }
        const auto folderOffset = static_cast<std::uint64_t>(folders[i].dataOffset) -
                                  result.info.fileNamesLength;
        if (folderOffset < tableStart + tableBytes || folderOffset > fileSize || !input.seek(folderOffset))
        {
            result.error = "BSA folder data offset exceeds archive bounds";
            return result;
        }

        std::string directoryName;
        if (result.info.archiveFlags & kDirectoryNamesFlag)
        {
            std::uint8_t nameLength = 0;
            if (!input.read_exact(&nameLength, 1) || nameLength == 0)
            {
                result.error = "Invalid or truncated BSA directory name";
                return result;
            }
            directoryName.resize(nameLength);
            if (!input.read_exact(directoryName.data(), nameLength))
            {
                result.error = "Truncated BSA directory name";
                return result;
            }
            while (!directoryName.empty() && directoryName.back() == '\0')
                directoryName.pop_back();
        }
        result.directories.push_back({std::move(directoryName), folders[i].nameHash,
                                      static_cast<std::size_t>(totalFiles), folders[i].count});
        const auto recordBytes = static_cast<std::uint64_t>(folders[i].count) * kRecordSize;
        if (recordBytes > fileSize - input.position())
        {
            result.error = "BSA file-record block exceeds archive size";
            return result;
        }
        auto& records = fileRecords[i];
        records.resize(static_cast<std::size_t>(recordBytes));
        if (!input.read_exact(records.data(), records.size()))
        {
            result.error = "Truncated BSA file records";
            return result;
        }
        fileNameTableOffset = std::max(fileNameTableOffset, input.position());
        totalFiles += folders[i].count;
        if (totalFiles > result.info.fileCount)
        {
            result.error = "BSA folder file counts exceed header count";
            return result;
        }
    }
    if (totalFiles != result.info.fileCount)
    {
        result.error = "BSA folder file counts do not match header";
        return result;
    }

    std::vector<std::string> fileNames;
    fileNames.reserve(result.info.fileCount);
    if (result.info.archiveFlags & kFileNamesFlag)
    {
        if (fileNameTableOffset > fileSize || result.info.fileNamesLength > fileSize - fileNameTableOffset ||
            !input.seek(fileNameTableOffset))
        {
            result.error = "BSA filename table exceeds archive size";
            return result;
        }
        std::vector<char> names(result.info.fileNamesLength);
        if (!input.read_exact(names.data(), names.size()))
        {
            result.error = "Truncated BSA filename table";
            return result;
        }
        std::size_t cursor = 0;
        for (std::uint32_t i = 0; i < result.info.fileCount; ++i)
        {
            if (cursor >= names.size())
            {
                result.error = "BSA filename table has too few names";
                return result;
            }
            const auto begin = names.begin() + static_cast<std::ptrdiff_t>(cursor);
            const auto end = std::find(begin, names.end(), '\0');
            if (end == names.end())
            {
                result.error = "Unterminated name in BSA filename table";
                return result;
            }
            fileNames.emplace_back(begin, end);
            cursor = static_cast<std::size_t>(end - names.begin()) + 1;
        }
        // Retail Fallout - Voices1.bsa pads the declared table with NUL bytes.
        if (std::any_of(names.begin() + static_cast<std::ptrdiff_t>(cursor), names.end(),
                        [](auto byte) { return byte != 0; }))
        {
            result.error = "BSA filename table contains nonzero bytes beyond its file names";
            return result;
        }
    }

    result.files.reserve(result.info.fileCount);
    std::size_t nameIndex = 0;
    for (std::size_t directory = 0; directory < folders.size(); ++directory)
    {
        for (std::uint32_t file = 0; file < folders[directory].count; ++file, ++nameIndex)
        {
            const auto* record = fileRecords[directory].data() + static_cast<std::size_t>(file) * 16;
            const auto sizeAndFlags = read_u32(record, 8);
            const auto storedSize = sizeAndFlags & ~kCompressionToggle;
            const bool compressed = ((result.info.archiveFlags & kCompressedByDefault) != 0) !=
                                    ((sizeAndFlags & kCompressionToggle) != 0);
            const auto dataOffset = read_u32(record, 12);
            if (dataOffset < fileNameTableOffset + result.info.fileNamesLength)
            {
                result.error = "BSA file data overlaps archive metadata";
                result.files.clear();
                return result;
            }
            if (dataOffset > fileSize || storedSize > fileSize - dataOffset)
            {
                result.error = "BSA file data range exceeds archive size";
                result.files.clear();
                return result;
            }

            std::string filePath;
            if (!result.directories[directory].name.empty())
            {
                filePath = result.directories[directory].name;
                filePath.push_back('\\');
            }
            filePath += (result.info.archiveFlags & kFileNamesFlag)
                            ? fileNames[nameIndex]
                            : "<name-unavailable-" + std::to_string(nameIndex) + ">";
            const auto nameHash = std::uint64_t{read_u32(record, 0)} |
                                  (std::uint64_t{read_u32(record, 4)} << 32);
            result.files.push_back({std::move(filePath), storedSize, dataOffset, compressed, nameHash});
        }
    }

    result.valid = true;
    return result;
}

const BsaFileEntry* find_bsa_entry(const BsaArchiveResult& archive, std::string_view path)
{
    if (!archive.valid)
        return nullptr;
    const auto separator = path.find_last_of('\\');
    const auto directoryName = separator == std::string_view::npos ? std::string_view{} : path.substr(0, separator);
    const auto directoryHash = bsa_folder_hash(directoryName);
    const auto fileHash = bsa_file_hash(path);
    const auto same_name = [](std::string_view left, std::string_view right) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
        return std::equal(left.begin(), left.end(), right.begin(), right.end(),
            [&](char a, char b) { return lower(a) == lower(b); });
    };
    const BsaFileEntry* caseMatch = nullptr;
    for (const auto& directory : archive.directories)
    {
        if (directory.nameHash != directoryHash || !same_name(directory.name, directoryName))
            continue;
        if (directory.firstFile > archive.files.size() ||
            directory.fileCount > archive.files.size() - directory.firstFile)
            continue;
        for (std::size_t i = 0; i < directory.fileCount; ++i)
        {
            const auto& entry = archive.files[directory.firstFile + i];
            if (entry.nameHash == fileHash && entry.path == path)
                return &entry;
            if (entry.nameHash == fileHash && !caseMatch && same_name(entry.path, path))
                caseMatch = &entry;
        }
    }
    // Preserve named lookup for archives with missing or inconsistent hashes.
    const auto found = std::find_if(archive.files.begin(), archive.files.end(),
        [path](const auto& entry) { return entry.path == path; });
    return found == archive.files.end() ? caseMatch : &*found;
}

BsaReadResult read_bsa_entry(const std::string& archivePath, const BsaHeaderInfo& info, const BsaFileEntry& entry)
{
    constexpr std::uint32_t kEmbeddedNameFlag = 0x00000100;
    constexpr std::uint64_t kMaxDecodedBytes = 512ull * 1024 * 1024;
    BsaReadResult result;

    ReadOnlyFile input(std::filesystem::u8path(archivePath));
    if (!input)
    {
        result.error = "Cannot open BSA archive";
        return result;
    }
    const auto archiveSize = input.size();
    if (entry.dataOffset > archiveSize || entry.storedSize > archiveSize - entry.dataOffset)
    {
        result.error = "BSA entry range exceeds archive size";
        return result;
    }
    if (entry.storedSize > kMaxDecodedBytes)
    {
        result.error = "Stored BSA entry exceeds 512 MiB safety limit";
        return result;
    }

    if (!input.seek(entry.dataOffset))
    {
        result.error = "Cannot seek to BSA entry";
        return result;
    }
    std::vector<std::uint8_t> payload(entry.storedSize);
    if (!input.read_exact(payload.data(), payload.size()))
    {
        result.error = "Truncated BSA entry";
        return result;
    }

    if (info.archiveFlags & kEmbeddedNameFlag)
    {
        if (payload.empty() || static_cast<std::size_t>(payload[0]) + 1 > payload.size())
        {
            result.error = "Invalid embedded BSA filename";
            return result;
        }
        payload.erase(payload.begin(), payload.begin() + payload[0] + 1);
    }

    if (entry.compressed)
    {
        if (payload.size() < 4)
        {
            result.error = "Compressed BSA entry lacks uncompressed-size prefix";
            return result;
        }
        const auto decodedSize = static_cast<std::uint32_t>(payload[0]) |
                                 (static_cast<std::uint32_t>(payload[1]) << 8) |
                                 (static_cast<std::uint32_t>(payload[2]) << 16) |
                                 (static_cast<std::uint32_t>(payload[3]) << 24);
        if (decodedSize > kMaxDecodedBytes)
        {
            result.error = "Decoded BSA entry exceeds 512 MiB safety limit";
            return result;
        }
        result.bytes.resize(std::max(decodedSize, 1u));
        if (!decode_zlib(payload.data() + 4, static_cast<uInt>(payload.size() - 4),
                         result.bytes.data(), static_cast<uInt>(result.bytes.size()), decodedSize))
        {
            result.bytes.clear();
            result.error = "Invalid or truncated zlib payload in BSA entry";
            return result;
        }
        result.bytes.resize(decodedSize);
        result.valid = true;
        return result;
    }
    result.bytes = std::move(payload);
    result.valid = true;
    return result;
}
