#include "nv64/bsa_header.hpp"
#include "nv64/data_inventory.hpp"

#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    if (argc != 3 || std::string_view(argv[1]) != "--data") {
        std::cerr << "Usage: nv64_engine --data <Fallout Data directory>\n";
        return 2;
    }

    nv64::DataInventory inventory;
    std::string error;
    if (!nv64::inspect_data_directory(argv[2], inventory, error)) {
        std::cerr << "Startup failed: " << error << '\n';
        return 1;
    }

    std::cout << "NV64 x64 bootstrap\n"
              << "Data: " << inventory.data_directory.string() << '\n'
              << "Plugins: " << inventory.plugin_count << '\n'
              << "BSA archives: " << inventory.archive_count << '\n';

    for (const auto& archive_path : inventory.bsa_archives) {
        nv64::BsaHeader header;
        if (!nv64::read_bsa_v104_header(archive_path, header, error)) {
            std::cerr << "BSA error [" << archive_path.string() << "]: " << error << '\n';
            return 1;
        }

        std::cout << "BSA v" << header.version << " "
                  << archive_path.filename().string()
                  << ": " << header.folder_count << " folders, "
                  << header.file_count << " files\n";
    }

    return 0;
}
