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
    return 0;
}
