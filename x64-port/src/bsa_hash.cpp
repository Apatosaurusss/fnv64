#include "bsa_hash.hpp"

#include <cstddef>
#include <string>

namespace
{
constexpr std::uint32_t kHashMultiplier = 0x1003Fu;

// The low dword carries the first, last and second-to-last stem characters, the stem length, and a marker for the
// four extensions the format names.
std::uint32_t low_dword(const char* stem, std::size_t length, std::string_view extension)
{
    std::uint32_t low = 0;
    if (length > 0)
    {
        low = static_cast<std::uint8_t>(stem[length - 1]);
        if (length > 2)
            low |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(stem[length - 2])) << 8;
        low |= static_cast<std::uint32_t>(length) << 16;
        low |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(stem[0])) << 24;
    }

    if (extension == ".kf")
        low |= 0x80u;
    else if (extension == ".nif")
        low |= 0x8000u;
    else if (extension == ".dds")
        low |= 0x8080u;
    else if (extension == ".wav")
        low |= 0x80000000u;
    return low;
}

std::uint32_t roll(const char* bytes, std::size_t count)
{
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < count; ++i)
        value = value * kHashMultiplier + static_cast<std::uint8_t>(bytes[i]);
    return value;
}
} // namespace

std::uint64_t bsa_name_hash(std::string_view stem, std::string_view extension)
{
    // Lower-case and normalise the separator the way the reference does before hashing. Strings, not fixed buffers:
    // a long name must not be silently truncated into a different hash.
    std::string lowered(stem);
    for (char& c : lowered)
    {
        if (c == '/')
            c = '\\';
        else if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    std::string extensionLowered(extension);
    for (char& c : extensionLowered)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }

    const std::size_t length = lowered.size();
    const std::size_t extensionLength = extensionLowered.size();
    const std::uint32_t low = low_dword(lowered.data(), length, extensionLowered);

    // The high dword is the sum of two rolling hashes: the stem between its first and last two characters, and the
    // extension. Addition, not chaining; the original wraps modulo 2^32.
    std::uint32_t high = 0;
    if (length > 2)
        high = roll(lowered.data() + 1, length - 3);
    high += roll(extensionLowered.data(), extensionLength);

    return (static_cast<std::uint64_t>(high) << 32) | low;
}

std::uint64_t bsa_file_hash(std::string_view path)
{
    // The engine hashes a file record's name, which excludes the folder path.
    const std::size_t separator = path.find_last_of("\\/");
    const std::string_view name = separator == std::string_view::npos ? path : path.substr(separator + 1);
    const std::size_t dot = name.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0)
        return bsa_name_hash(name, {});
    return bsa_name_hash(name.substr(0, dot), name.substr(dot));
}

std::uint64_t bsa_folder_hash(std::string_view path)
{
    return bsa_name_hash(path, {});
}
