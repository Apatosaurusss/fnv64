#include "bsa_header.hpp"

#include <limits>

namespace
{
constexpr std::size_t kHeaderSize = 0x24;
constexpr std::uint64_t kRecordSize = 0x10;
constexpr std::uint32_t kMaxEntries = 1u << 24;

std::uint16_t read_u16(const std::uint8_t* bytes, std::size_t offset)
{
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1]) << 8);
}

std::uint32_t read_u32(const std::uint8_t* bytes, std::size_t offset)
{
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

BsaHeaderResult fail(const char* message)
{
    BsaHeaderResult result;
    result.error = message;
    return result;
}
} // namespace

BsaHeaderResult parse_bsa_header(const std::uint8_t* bytes, std::size_t byteCount, std::uint64_t archiveSize)
{
    if (bytes == nullptr || byteCount < kHeaderSize)
        return fail("BSA header is truncated");
    if (bytes[0] != 'B' || bytes[1] != 'S' || bytes[2] != 'A' || bytes[3] != 0)
        return fail("Invalid BSA signature");

    BsaHeaderInfo info{};
    info.version = read_u32(bytes, 4);
    info.folderRecordOffset = read_u32(bytes, 8);
    info.archiveFlags = read_u32(bytes, 12);
    info.directoryCount = read_u32(bytes, 16);
    info.fileCount = read_u32(bytes, 20);
    info.directoryNamesLength = read_u32(bytes, 24);
    info.fileNamesLength = read_u32(bytes, 28);
    info.contentFlags = read_u16(bytes, 32);

    if (info.folderRecordOffset < kHeaderSize)
        return fail("Invalid BSA folder-record offset");
    if (info.version < 0x67 || info.version > 0x68)
        return fail("Unsupported BSA version (expected 0x67 or 0x68)");
    if (info.directoryCount > kMaxEntries || info.fileCount > kMaxEntries)
        return fail("BSA entry count exceeds safety limit");

    const std::uint64_t directoriesBytes = static_cast<std::uint64_t>(info.directoryCount) * kRecordSize;
    const std::uint64_t filesBytes = static_cast<std::uint64_t>(info.fileCount) * kRecordSize;
    const std::uint64_t minimumSize = info.folderRecordOffset + directoriesBytes + filesBytes +
                                      info.directoryNamesLength + info.fileNamesLength;
    if (minimumSize < info.folderRecordOffset || minimumSize > archiveSize)
        return fail("BSA tables exceed archive size");

    BsaHeaderResult result;
    result.valid = true;
    result.info = info;
    return result;
}
