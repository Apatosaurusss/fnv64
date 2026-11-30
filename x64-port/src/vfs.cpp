#include "vfs.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace
{
// Backslashes, and a lower-case copy for case-insensitive comparison.
std::string normalized(std::string_view path)
{
    std::string result(path);
    std::replace(result.begin(), result.end(), '/', '\\');
    return result;
}

bool same_name(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
        if (lower(a[i]) != lower(b[i]))
            return false;
    }
    return true;
}
} // namespace

bool VirtualFileSystem::add_loose_root(std::string root, std::string& error)
{
    if (root.empty())
    {
        error = "empty loose root";
        return false;
    }
    std::error_code code;
    if (!std::filesystem::is_directory(std::filesystem::u8path(root), code))
    {
        error = "loose root is not a directory: " + root;
        return false;
    }
    looseRoots_.push_back(std::move(root));
    return true;
}

bool VirtualFileSystem::add_archive(const std::string& archivePath, std::string& error)
{
    auto index = index_bsa_archive(archivePath);
    if (!index.valid)
    {
        error = archivePath + ": " + index.error;
        return false;
    }
    archivePaths_.push_back(archivePath);
    archives_.push_back(std::move(index));
    return true;
}

std::optional<std::vector<std::uint8_t>> VirtualFileSystem::read(const std::string& virtualPath,
                                                                std::string& error) const
{
    const std::string wanted = normalized(virtualPath);

    // Loose files first, later roots first.
    for (auto root = looseRoots_.rbegin(); root != looseRoots_.rend(); ++root)
    {
        const auto candidate = std::filesystem::u8path(*root) / std::filesystem::u8path(wanted);
        std::error_code code;
        if (!std::filesystem::is_regular_file(candidate, code))
            continue;
        std::ifstream stream(candidate, std::ios::binary);
        if (!stream)
        {
            error = "cannot open loose file: " + candidate.string();
            return std::nullopt;
        }
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }

    // Then archives, later first.
    for (std::size_t i = archives_.size(); i-- > 0;)
    {
        const auto* entry = find_bsa_entry(archives_[i], wanted);
        if (!entry)
            continue;
        auto result = read_bsa_entry(archivePaths_[i], archives_[i].info, *entry);
        if (!result.valid)
        {
            error = archivePaths_[i] + ": " + result.error;
            return std::nullopt;
        }
        return std::move(result.bytes);
    }

    error = "not found: " + wanted;
    return std::nullopt;
}

bool VirtualFileSystem::exists(const std::string& virtualPath) const
{
    std::string error;
    return read(virtualPath, error).has_value();
}
