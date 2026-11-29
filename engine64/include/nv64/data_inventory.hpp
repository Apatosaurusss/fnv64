#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace nv64 {

struct DataInventory {
    std::filesystem::path data_directory;
    std::vector<std::filesystem::path> bsa_archives;
    std::size_t plugin_count = 0;
    std::size_t archive_count = 0;
};

bool inspect_data_directory(
    const std::filesystem::path& data_directory,
    DataInventory& inventory,
    std::string& error);

} // namespace nv64
