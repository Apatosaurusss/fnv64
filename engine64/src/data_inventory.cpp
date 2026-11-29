#include "nv64/data_inventory.hpp"

#include <cctype>
#include <system_error>

namespace nv64 {
namespace {

std::string lowercase_ascii(std::string value)
{
    for (char& character : value) {
        const auto byte = static_cast<unsigned char>(character);
        character = static_cast<char>(std::tolower(byte));
    }
    return value;
}

} // namespace

bool inspect_data_directory(
    const std::filesystem::path& data_directory,
    DataInventory& inventory,
    std::string& error)
{
    inventory = {};
    error.clear();

    std::error_code status_error;
    if (!std::filesystem::is_directory(data_directory, status_error)) {
        error = status_error
            ? "Cannot inspect data directory: " + status_error.message()
            : "Data path is not a directory";
        return false;
    }

    bool found_master = false;
    std::error_code iteration_error;
    for (std::filesystem::directory_iterator iterator(data_directory, iteration_error), end;
         iterator != end && !iteration_error;
         iterator.increment(iteration_error)) {
        std::error_code entry_error;
        if (!iterator->is_regular_file(entry_error) || entry_error) {
            continue;
        }

        const std::string filename = lowercase_ascii(iterator->path().filename().string());
        const std::string extension = lowercase_ascii(iterator->path().extension().string());

        if (filename == "falloutnv.esm") {
            found_master = true;
        }
        if (extension == ".esm" || extension == ".esp" || extension == ".esl") {
            ++inventory.plugin_count;
        } else if (extension == ".bsa") {
            inventory.bsa_archives.push_back(iterator->path());
            ++inventory.archive_count;
        }
    }

    if (iteration_error) {
        error = "Cannot read data directory: " + iteration_error.message();
        return false;
    }
    if (!found_master) {
        error = "FalloutNV.esm not found in data directory";
        return false;
    }

    inventory.data_directory = data_directory;
    return true;
}

} // namespace nv64
