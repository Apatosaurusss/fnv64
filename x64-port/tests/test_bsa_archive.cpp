#include "bsa_header.hpp"
#include "bsa_hash.hpp"
#include "test_support.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>

namespace
{
void put_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

void put_file_record(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t dataOffset)
{
    put_u32(bytes, offset + 8, 1);
    put_u32(bytes, offset + 12, dataOffset);
}

struct TemporaryBsa
{
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("fnv64-bsa-offset-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()) + ".bsa");
    ~TemporaryBsa() { std::error_code ignored; std::filesystem::remove(path, ignored); }
};
} // namespace

TEST_CASE(bsa_index_uses_folder_record_offsets)
{
    constexpr std::size_t headerSize = 36;
    constexpr std::size_t folderTableSize = 32;
    constexpr std::size_t folderDataStart = headerSize + folderTableSize;
    constexpr std::size_t betaFolderBlockSize = 6 + 16;
    constexpr std::size_t alphaFolderBlockSize = 7 + 16;
    constexpr std::size_t fileNamesLength = 12;
    constexpr std::size_t fileNamesOffset = folderDataStart + betaFolderBlockSize + alphaFolderBlockSize;
    constexpr std::size_t fileDataOffset = fileNamesOffset + fileNamesLength;
    std::vector<std::uint8_t> bytes(fileDataOffset + 2, 0);

    bytes[0] = 'B'; bytes[1] = 'S'; bytes[2] = 'A'; bytes[3] = 0;
    put_u32(bytes, 4, 0x68);
    put_u32(bytes, 8, headerSize);
    put_u32(bytes, 12, 0x03); // folder and file names are present
    put_u32(bytes, 16, 2);
    put_u32(bytes, 20, 2);
    put_u32(bytes, 24, 13);
    put_u32(bytes, 28, fileNamesLength);

    // The folder table lists alpha then beta, but their data blocks are physically reversed.
    put_u32(bytes, headerSize + 8, 1);
    put_u32(bytes, headerSize + 12, static_cast<std::uint32_t>(folderDataStart + betaFolderBlockSize +
                                                                fileNamesLength));
    put_u32(bytes, headerSize + 16 + 8, 1);
    put_u32(bytes, headerSize + 16 + 12, static_cast<std::uint32_t>(folderDataStart + fileNamesLength));

    auto at = folderDataStart;
    bytes[at++] = 5; // "beta\0"
    bytes[at++] = 'b'; bytes[at++] = 'e'; bytes[at++] = 't'; bytes[at++] = 'a'; bytes[at++] = 0;
    put_file_record(bytes, at, static_cast<std::uint32_t>(fileDataOffset + 1)); // beta -> B.dat
    put_u32(bytes, at, 0x76543210u);
    put_u32(bytes, at + 4, 0xfedcba98u);
    at += 16;
    bytes[at++] = 6; // "alpha\0"
    bytes[at++] = 'a'; bytes[at++] = 'l'; bytes[at++] = 'p'; bytes[at++] = 'h'; bytes[at++] = 'a'; bytes[at++] = 0;
    put_file_record(bytes, at, static_cast<std::uint32_t>(fileDataOffset)); // alpha -> A.dat
    put_u32(bytes, at, 0x89abcdefu);
    put_u32(bytes, at + 4, 0x01234567u);

    constexpr char names[] = "A.dat\0B.dat\0";
    for (std::size_t i = 0; i < fileNamesLength; ++i)
        bytes[fileNamesOffset + i] = static_cast<std::uint8_t>(names[i]);

    TemporaryBsa fixture;
    {
        std::ofstream output(fixture.path, std::ios::binary);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK(static_cast<bool>(output));
    }

    const auto result = index_bsa_archive(fixture.path.string());
    CHECK(result.valid);
    CHECK_EQ(result.files.size(), 2u);
    CHECK_EQ(result.files[0].path, std::string("alpha\\A.dat"));
    CHECK_EQ(result.files[1].path, std::string("beta\\B.dat"));
    CHECK_EQ(result.files[0].nameHash, 0x0123456789abcdefull);
    CHECK_EQ(result.files[1].nameHash, 0xfedcba9876543210ull);

    // A declared filename table can contain NUL padding, as in the retail voice archive.
    put_u32(bytes, 28, fileNamesLength + 1);
    put_u32(bytes, headerSize + 12, static_cast<std::uint32_t>(folderDataStart + betaFolderBlockSize +
                                                               fileNamesLength + 1));
    put_u32(bytes, headerSize + 16 + 12, static_cast<std::uint32_t>(folderDataStart + fileNamesLength + 1));
    put_file_record(bytes, folderDataStart + 6, static_cast<std::uint32_t>(fileDataOffset + 2));
    put_file_record(bytes, folderDataStart + betaFolderBlockSize + 7, static_cast<std::uint32_t>(fileDataOffset + 1));
    bytes.push_back(0);
    {
        std::ofstream output(fixture.path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK(static_cast<bool>(output));
    }
    CHECK(index_bsa_archive(fixture.path.string()).valid);

    bytes[fileDataOffset] = 1;
    {
        std::ofstream output(fixture.path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK(static_cast<bool>(output));
    }
    const auto malformed = index_bsa_archive(fixture.path.string());
    CHECK_EQ(malformed.valid, false);

    bytes[fileDataOffset] = 0;
    put_file_record(bytes, folderDataStart + betaFolderBlockSize + 7, static_cast<std::uint32_t>(fileDataOffset));
    {
        std::ofstream output(fixture.path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK(static_cast<bool>(output));
    }
    const auto overlap = index_bsa_archive(fixture.path.string());
    CHECK_EQ(overlap.valid, false);
    CHECK_EQ(overlap.error, std::string("BSA file data overlaps archive metadata"));
}

TEST_CASE(bsa_lookup_checks_names_after_hash_matches)
{
    constexpr std::string_view wanted = "alpha\\right.dat";
    const auto fileHash = bsa_file_hash(wanted);
    const auto folderHash = bsa_folder_hash("alpha");
    BsaArchiveResult archive;
    archive.valid = true;
    archive.directories = {{"beta", folderHash, 0, 1}, {"alpha", folderHash, 1, 2}};
    archive.files = {{"beta\\right.dat", 1, 100, false, fileHash},
                     {"alpha\\wrong.dat", 1, 101, false, fileHash},
                     {std::string(wanted), 1, 102, false, fileHash}};
    CHECK(find_bsa_entry(archive, wanted) == &archive.files[2]);
    CHECK(find_bsa_entry(archive, "alpha\\missing.dat") == nullptr);

    archive.files[2].nameHash = 0;
    CHECK(find_bsa_entry(archive, wanted) == &archive.files[2]);
    archive.valid = false;
    CHECK(find_bsa_entry(archive, wanted) == nullptr);
}
