#include "nv64/bsa_header.hpp"

#include <array>
#include <cstddef>
#include <fstream>
#include <system_error>

namespace nv64 {
namespace {

constexpr std::size_t header_size = 36;
constexpr std::uint32_t bsa_v104 = 104;
constexpr std::size_t v104_folder_record_size = 16;

std::uint32_t read_u32_le(const std::array<unsigned char, header_size>& bytes, std::size_t offset)
{
    return static_cast<std::uint32_t>(bytes[offset])
        | (static_cast<std::uint32_t>(bytes[offset + 1]) << 8U)
        | (static_cast<std::uint32_t>(bytes[offset + 2]) << 16U)
        | (static_cast<std::uint32_t>(bytes[offset + 3]) << 24U);
}

std::uint16_t read_u16_le(const std::array<unsigned char, header_size>& bytes, std::size_t offset)
{
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(bytes[offset])
        | (static_cast<std::uint16_t>(bytes[offset + 1]) << 8U));
}

} // namespace

bool read_bsa_v104_header(
    const std::filesystem::path& archive_path,
    BsaHeader& header,
    std::string& error)
{
    header = {};
    error.clear();

    std::ifstream stream(archive_path, std::ios::binary);
    if (!stream) {
        error = "Cannot open BSA archive";
        return false;
    }

    std::array<unsigned char, header_size> bytes{};
    stream.read(
        reinterpret_cast<char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    if (stream.gcount() != static_cast<std::streamsize>(bytes.size())) {
        error = "BSA header is truncated";
        return false;
    }

    if (bytes[0] != 'B' || bytes[1] != 'S' || bytes[2] != 'A' || bytes[3] != 0) {
        error = "Invalid BSA signature";
        return false;
    }

    BsaHeader parsed;
    parsed.version = read_u32_le(bytes, 4);
    parsed.folder_record_offset = read_u32_le(bytes, 8);
    parsed.archive_flags = read_u32_le(bytes, 12);
    parsed.folder_count = read_u32_le(bytes, 16);
    parsed.file_count = read_u32_le(bytes, 20);
    parsed.total_folder_name_length = read_u32_le(bytes, 24);
    parsed.total_file_name_length = read_u32_le(bytes, 28);
    parsed.file_flags = read_u16_le(bytes, 32);

    if (parsed.version != bsa_v104) {
        error = "Unsupported BSA version; Fallout: New Vegas uses version 104";
        return false;
    }

    std::error_code size_error;
    const std::uintmax_t archive_size = std::filesystem::file_size(archive_path, size_error);
    if (size_error) {
        error = "Cannot read BSA size: " + size_error.message();
        return false;
    }
    if (parsed.folder_record_offset > archive_size) {
        error = "BSA folder-record offset is outside the archive";
        return false;
    }
    const std::uintmax_t remaining = archive_size - parsed.folder_record_offset;
    if (parsed.folder_count > remaining / v104_folder_record_size) {
        error = "BSA folder-record table is truncated";
        return false;
    }

    header = parsed;
    return true;
}

} // namespace nv64
