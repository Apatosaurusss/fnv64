#include "bsa_header.hpp"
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
    at += 16;
    bytes[at++] = 6; // "alpha\0"
    bytes[at++] = 'a'; bytes[at++] = 'l'; bytes[at++] = 'p'; bytes[at++] = 'h'; bytes[at++] = 'a'; bytes[at++] = 0;
    put_file_record(bytes, at, static_cast<std::uint32_t>(fileDataOffset)); // alpha -> A.dat

    constexpr char names[] = "A.dat\0B.dat\0";
    for (std::size_t i = 0; i < fileNamesLength; ++i)
        bytes[fileNamesOffset + i] = static_cast<std::uint8_t>(names[i]);

    TemporaryBsa fixture;
    {
        std::ofstream output(fixture.path, std::ios::binary);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK(static_cast<bool>(output));
    }

    const auto result = index_bsa_archive(fixture.path.u8string());
    CHECK(result.valid);
    CHECK_EQ(result.files.size(), 2u);
    CHECK_EQ(result.files[0].path, std::string("alpha\\A.dat"));
    CHECK_EQ(result.files[1].path, std::string("beta\\B.dat"));

    // Include two distinct payload bytes after the declared table and any padding.
    bytes.resize(fileDataOffset + 3);
    put_file_record(bytes, folderDataStart + 6, static_cast<std::uint32_t>(fileDataOffset + 2));
    put_file_record(bytes, folderDataStart + betaFolderBlockSize + 7,
                    static_cast<std::uint32_t>(fileDataOffset + 1));
    put_u32(bytes, 28, fileNamesLength + 1);
    put_u32(bytes, headerSize + 12, static_cast<std::uint32_t>(folderDataStart + betaFolderBlockSize +
                                                               fileNamesLength + 1));
    put_u32(bytes, headerSize + 16 + 12, static_cast<std::uint32_t>(folderDataStart + fileNamesLength + 1));

    const auto write_fixture = [&] {
        std::ofstream output(fixture.path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        output.close();
        CHECK(static_cast<bool>(output));
    };
    write_fixture();
    CHECK(index_bsa_archive(fixture.path.u8string()).valid);

    bytes[fileDataOffset] = 'X';
    write_fixture();
    const auto malformed = index_bsa_archive(fixture.path.u8string());
    CHECK(!malformed.valid);
    CHECK(malformed.error.find("nonzero bytes") != std::string::npos);
}
