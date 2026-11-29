#include "bsa_header.hpp"
#include "test_support.hpp"

#include <array>
#include <cstdint>

namespace
{
constexpr std::size_t kHeaderSize = 36;

void put_u16(std::uint8_t* bytes, std::uint16_t value)
{
    bytes[0] = static_cast<std::uint8_t>(value);
    bytes[1] = static_cast<std::uint8_t>(value >> 8);
}

void put_u32(std::uint8_t* bytes, std::uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        bytes[i] = static_cast<std::uint8_t>(value >> (8 * i));
}

struct Header
{
    std::array<std::uint8_t, kHeaderSize> bytes{};
    std::uint64_t archiveSize = 0;
};

Header make_header(std::uint32_t version = 0x68, std::uint32_t folderRecordOffset = kHeaderSize,
                   std::uint32_t directoryCount = 0, std::uint32_t fileCount = 0,
                   std::uint32_t directoryNamesLength = 0, std::uint32_t fileNamesLength = 0)
{
    Header header;
    header.bytes[0] = 'B';
    header.bytes[1] = 'S';
    header.bytes[2] = 'A';
    header.bytes[3] = 0;
    put_u32(header.bytes.data() + 4, version);
    put_u32(header.bytes.data() + 8, folderRecordOffset);
    put_u32(header.bytes.data() + 12, 0x100);   // archive flags
    put_u32(header.bytes.data() + 16, directoryCount);
    put_u32(header.bytes.data() + 20, fileCount);
    put_u32(header.bytes.data() + 24, directoryNamesLength);
    put_u32(header.bytes.data() + 28, fileNamesLength);
    put_u16(header.bytes.data() + 32, 0x0003);  // content flags: meshes and textures
    header.archiveSize = static_cast<std::uint64_t>(folderRecordOffset) + 16ull * directoryCount +
                         16ull * fileCount + directoryNamesLength + fileNamesLength;
    return header;
}
} // namespace

TEST_CASE(bsa_header_decodes_every_field)
{
    const auto header = make_header(0x68, 0x24, 3, 7, 11, 13);
    const auto result = parse_bsa_header(header.bytes.data(), header.bytes.size(), header.archiveSize);
    CHECK(result.valid);
    CHECK(result.error.empty());
    CHECK_EQ(result.info.version, 0x68);
    CHECK_EQ(result.info.folderRecordOffset, 0x24);
    CHECK_EQ(result.info.archiveFlags, 0x100);
    CHECK_EQ(result.info.directoryCount, 3);
    CHECK_EQ(result.info.fileCount, 7);
    CHECK_EQ(result.info.directoryNamesLength, 11);
    CHECK_EQ(result.info.fileNamesLength, 13);
    CHECK_EQ(result.info.contentFlags, 3);
}

TEST_CASE(bsa_header_accepts_version_67)
{
    const auto header = make_header(0x67);
    CHECK(parse_bsa_header(header.bytes.data(), header.bytes.size(), header.archiveSize).valid);
}

TEST_CASE(bsa_header_rejects_bad_signature)
{
    auto header = make_header();
    header.bytes[3] = 'x';
    const auto result = parse_bsa_header(header.bytes.data(), header.bytes.size(), header.archiveSize);
    CHECK(!result.valid);
    CHECK(!result.error.empty());
}

TEST_CASE(bsa_header_rejects_truncated_and_null_input)
{
    const auto header = make_header();
    CHECK(!parse_bsa_header(header.bytes.data(), kHeaderSize - 1, header.archiveSize).valid);
    CHECK(!parse_bsa_header(nullptr, kHeaderSize, header.archiveSize).valid);
}

TEST_CASE(bsa_header_rejects_unsupported_versions)
{
    const auto older = make_header(0x66);
    CHECK(!parse_bsa_header(older.bytes.data(), older.bytes.size(), older.archiveSize).valid);
    const auto newer = make_header(0x69);
    CHECK(!parse_bsa_header(newer.bytes.data(), newer.bytes.size(), newer.archiveSize).valid);
}

TEST_CASE(bsa_header_rejects_folder_offset_inside_the_header)
{
    const auto header = make_header(0x68, kHeaderSize - 1);
    CHECK(!parse_bsa_header(header.bytes.data(), header.bytes.size(), header.archiveSize).valid);
}

TEST_CASE(bsa_header_rejects_tables_past_the_archive_end)
{
    const auto header = make_header(0x68, 0x24, 2, 2, 0, 0);
    CHECK(!parse_bsa_header(header.bytes.data(), header.bytes.size(), header.archiveSize - 1).valid);
}

TEST_CASE(bsa_header_rejects_entry_counts_over_the_limit)
{
    const auto header = make_header(0x68, 0x24, (1u << 24) + 1, 0, 0, 0);
    CHECK(!parse_bsa_header(header.bytes.data(), header.bytes.size(), header.archiveSize).valid);
}

// The table fit check runs in 64-bit arithmetic: a name block near 4 GiB must be accepted for a larger archive
// and rejected for one that ends at 4 GiB.
TEST_CASE(bsa_header_checks_table_bounds_above_four_gib)
{
    const auto header = make_header(0x68, 0x24, 0, 0, 0, 0xffffffffu);
    CHECK(parse_bsa_header(header.bytes.data(), header.bytes.size(), 0x140000000ull).valid);
    CHECK(!parse_bsa_header(header.bytes.data(), header.bytes.size(), 0xffffffffull).valid);
}
