#include "bsa_hash.hpp"
#include "test_support.hpp"

// Expected values were produced by calling the original ComputeNameHash (0x00afd4e0) in the probe, one case at a
// time; see tests/probe. They are the executable's answers, not another project's constants.
TEST_CASE(bsa_hash_matches_the_original_file_hashes)
{
    CHECK_EQ(bsa_name_hash("tutorial_menu", ".xml"), 0x04b1d76e740d6e75ull);
    CHECK_EQ(bsa_name_hash("death", ".kf"), 0x1776fd25640574e8ull);
    CHECK_EQ(bsa_name_hash("dummy", ".dds"), 0x8e50c6fd6405edf9ull);
    CHECK_EQ(bsa_name_hash("a", ".nif"), 0x92cd45fd61018061ull);
    CHECK_EQ(bsa_name_hash("ab", ".nif"), 0x92cd45fd61028062ull);
    CHECK_EQ(bsa_name_hash("zebra", ".wav"), 0x9798e8dbfa057261ull);
    CHECK_EQ(bsa_name_hash("VeryLongNameWithDigits123", ".nif"), 0x251f9a6f7619b233ull);
}

TEST_CASE(bsa_hash_is_case_insensitive_and_normalises_the_separator)
{
    CHECK_EQ(bsa_name_hash("DEATH", ".KF"), bsa_name_hash("death", ".kf"));
    CHECK_EQ(bsa_name_hash("tutorial_menu", ".XML"), bsa_name_hash("tutorial_menu", ".xml"));
    CHECK_EQ(bsa_name_hash("meshes/a", ""), bsa_name_hash("meshes\\a", ""));
}

TEST_CASE(bsa_hash_handles_empty_and_folder_names)
{
    CHECK_EQ(bsa_name_hash("", ""), 0ull);
    // A folder record has no extension and keeps its whole path in the stem.
    CHECK_EQ(bsa_name_hash("meshes", ""), 0x322f3a9a6d066573ull);
}

TEST_CASE(bsa_hash_splits_paths_like_the_archive_does)
{
    // A file record hashes its name component, not the folder path, and the extension comes from the last dot.
    CHECK_EQ(bsa_file_hash("menus\\tutorial_menu.xml"), bsa_name_hash("tutorial_menu", ".xml"));
    // A dot in a directory name is not an extension.
    CHECK_EQ(bsa_file_hash("meshes\\v1.2\\file"), bsa_name_hash("file", ""));
    // Folders never take an extension.
    CHECK_EQ(bsa_folder_hash("meshes\\v1.2"), bsa_name_hash("meshes\\v1.2", ""));
}
