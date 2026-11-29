#pragma once

#include <cstdint>
#include <string_view>

// The archive name hash written by the BSA format: a lower-cased name, '/' as '\\', the file extension hashed
// separately, and four extension markers in the low dword. The original is fnv_00afd4e0::ComputeNameHash at
// 0x00afd4e0, which takes the stem and the extension (including its dot) as separate strings and writes eight bytes.
//
// Provenance: the algorithm is public BSA format documentation; the values in the tests were produced by calling the
// original function in the probe (tests/probe), not copied from another project's source.
std::uint64_t bsa_name_hash(std::string_view stem, std::string_view extension);

// Convenience for a full path: splits the last '.' of the last component, so "meshes\\a\\b.nif" hashes as a file
// record and "meshes\\a" as a folder record.
std::uint64_t bsa_file_hash(std::string_view path);
std::uint64_t bsa_folder_hash(std::string_view path);
