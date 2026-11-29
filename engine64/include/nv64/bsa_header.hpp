#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace nv64 {

struct BsaHeader {
    std::uint32_t version = 0;
    std::uint32_t folder_record_offset = 0;
    std::uint32_t archive_flags = 0;
    std::uint32_t folder_count = 0;
    std::uint32_t file_count = 0;
    std::uint32_t total_folder_name_length = 0;
    std::uint32_t total_file_name_length = 0;
    std::uint16_t file_flags = 0;
};

bool read_bsa_v104_header(
    const std::filesystem::path& archive_path,
    BsaHeader& header,
    std::string& error);

} // namespace nv64
