#pragma once

#include "bsa_header.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Read-only virtual file system over loose files and BSA archives, with the engine's precedence: a loose file shadows
// an archive entry, and a later archive shadows an earlier one ("last loaded wins").
class VirtualFileSystem
{
public:
    bool add_loose_root(std::string root, std::string& error);
    bool add_archive(const std::string& archivePath, std::string& error);

    // virtualPath may use either separator; lookup is case-insensitive, as the engine's is.
    std::optional<std::vector<std::uint8_t>> read(const std::string& virtualPath, std::string& error) const;
    bool exists(const std::string& virtualPath) const;

    std::size_t loose_roots() const noexcept { return looseRoots_.size(); }
    std::size_t archives() const noexcept { return archives_.size(); }

private:
    std::vector<std::string> looseRoots_;
    std::vector<std::string> archivePaths_;
    std::vector<BsaArchiveResult> archives_;
};
