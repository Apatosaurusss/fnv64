#include "path_util.hpp"
#include "test_support.hpp"

#include <cstring>
#include <string>
#include <vector>

namespace
{
// The helpers mutate in place, so each case starts from a writable copy.
std::vector<char> buffer(const std::string& text)
{
    std::vector<char> bytes(text.begin(), text.end());
    bytes.push_back('\0');
    return bytes;
}

std::string text_of(const std::vector<char>& bytes)
{
    return std::string(bytes.data());
}
} // namespace

TEST_CASE(path_standardize_converts_and_collapses_separators)
{
    auto path = buffer("C:/Games//Fallout\\Data");
    CHECK(path_standardize(path.data()));
    CHECK_EQ(text_of(path), std::string("C:\\Games\\Fallout\\Data"));
}

TEST_CASE(path_standardize_keeps_the_unc_prefix_and_reports_no_change)
{
    auto unchanged = buffer("C:\\Games\\Fallout");
    CHECK_EQ(path_standardize(unchanged.data()), false);
    CHECK_EQ(text_of(unchanged), std::string("C:\\Games\\Fallout"));

    // The first two separators are kept, later duplicates are not.
    auto unc = buffer("\\\\server\\\\share");
    CHECK(path_standardize(unc.data()));
    CHECK_EQ(text_of(unc), std::string("\\\\server\\share"));
}

TEST_CASE(path_standardize_ignores_null_and_empty)
{
    CHECK_EQ(path_standardize(nullptr), false);
    auto empty = buffer("");
    CHECK_EQ(path_standardize(empty.data()), false);
    CHECK_EQ(text_of(empty), std::string(""));
}

TEST_CASE(path_remove_dot_slash_shifts_the_tail)
{
    auto path = buffer("C:\\Games\\.\\Fallout");
    path_remove_dot_slash(path.data());
    CHECK_EQ(text_of(path), std::string("C:\\Games\\Fallout"));

    auto repeated = buffer("C:\\a\\.\\b\\.\\c");
    path_remove_dot_slash(repeated.data());
    CHECK_EQ(text_of(repeated), std::string("C:\\a\\b\\c"));
}

TEST_CASE(path_remove_dot_slash_leaves_other_text_alone)
{
    auto path = buffer("C:\\Games\\..\\Fallout");
    path_remove_dot_slash(path.data());
    CHECK_EQ(text_of(path), std::string("C:\\Games\\..\\Fallout"));
}

TEST_CASE(path_is_relative_classifies_prefixes)
{
    CHECK_EQ(path_is_relative("data\\meshes"), true);
    CHECK_EQ(path_is_relative(""), true);
    CHECK_EQ(path_is_relative("a"), true);
    CHECK_EQ(path_is_relative("\\data"), false);
    CHECK_EQ(path_is_relative("/data"), false);
    CHECK_EQ(path_is_relative("C:\\data"), false);
    CHECK_EQ(path_is_relative("c:/data"), false);
    CHECK_EQ(path_is_relative("1:\\data"), true);   // not a drive letter
    CHECK_EQ(path_is_relative("::x"), true);
}

TEST_CASE(path_skip_prefix_preserves_empty_and_short_paths)
{
    char empty[] = "";
    char letter[] = "C";
    CHECK_EQ(path_skip_prefix(nullptr), nullptr);
    CHECK_EQ(path_skip_prefix(empty), static_cast<char*>(empty));
    CHECK_EQ(path_skip_prefix(letter), static_cast<char*>(letter));
}

TEST_CASE(path_skip_prefix_handles_unc_root_and_drive)
{
    auto unc = buffer("\\\\server\\share\\data\\file.nif");
    CHECK_EQ(std::string(path_skip_prefix(unc.data())), std::string("share\\data\\file.nif"));

    auto rooted = buffer("\\data\\file.nif");
    CHECK_EQ(std::string(path_skip_prefix(rooted.data())), std::string("data\\file.nif"));

    auto drive = buffer("C:\\data\\file.nif");
    CHECK_EQ(std::string(path_skip_prefix(drive.data())), std::string("data\\file.nif"));

    // A drive letter without a separator still loses the two-character prefix, as in the reference.
    auto bare = buffer("C:data");
    CHECK_EQ(std::string(path_skip_prefix(bare.data())), std::string("data"));

    auto relative = buffer("data\\file.nif");
    CHECK_EQ(std::string(path_skip_prefix(relative.data())), std::string("data\\file.nif"));
}

TEST_CASE(path_skip_prefix_returns_the_terminator_for_a_broken_unc_path)
{
    auto broken = buffer("\\\\server");
    const char* result = path_skip_prefix(broken.data());
    CHECK_EQ(*result, '\0');
}

// The expectations below are the reference (32-bit) function's output for the same inputs, produced by
// tests/differential/run_path_diff.py against nipath.cpp built with Visual C++ 2008 SP1.
TEST_CASE(path_build_absolute_joins_base_and_relative)
{
    char out[64];
    CHECK_EQ(path_build_absolute(out, sizeof out, "file.nif", "C:\\Games\\FNV"), 21u);
    CHECK_EQ(std::string(out), std::string("C:\\Games\\FNV\\file.nif"));

    // A base that already ends in a separator does not gain a second one.
    CHECK_EQ(path_build_absolute(out, sizeof out, "file.nif", "C:\\Games\\FNV\\"), 21u);
    CHECK_EQ(std::string(out), std::string("C:\\Games\\FNV\\file.nif"));

    // The relative side is normalized after joining, which collapses the doubled separator.
    CHECK_EQ(path_build_absolute(out, sizeof out, "\\abs\\f", "C:\\Games\\FNV"), 18u);
    CHECK_EQ(std::string(out), std::string("C:\\Games\\FNV\\abs\\f"));
}

TEST_CASE(path_build_absolute_removes_parent_segments)
{
    char out[64];
    CHECK_EQ(path_build_absolute(out, sizeof out, "..\\up\\file", "C:\\Games\\FNV"), 16u);
    CHECK_EQ(std::string(out), std::string("C:\\Games\\up\\file"));

    CHECK_EQ(path_build_absolute(out, sizeof out, "..\\..\\top", "C:\\Games\\FNV"), 6u);
    CHECK_EQ(std::string(out), std::string("C:\\top"));

    CHECK_EQ(path_build_absolute(out, sizeof out, "sub\\..\\..\\x", "C:\\Games\\FNV"), 10u);
    CHECK_EQ(std::string(out), std::string("C:\\Games\\x"));

    CHECK_EQ(path_build_absolute(out, sizeof out, "a\\..\\b", "C:\\Games\\FNV"), 14u);
    CHECK_EQ(std::string(out), std::string("C:\\Games\\FNV\\b"));

    CHECK_EQ(path_build_absolute(out, sizeof out, ".\\here", "C:\\Games\\FNV"), 17u);
    CHECK_EQ(std::string(out), std::string("C:\\Games\\FNV\\here"));
}

TEST_CASE(path_build_absolute_handles_unc_and_rooted_bases)
{
    char out[64];
    CHECK_EQ(path_build_absolute(out, sizeof out, "..\\up\\f", "\\\\server\\share"), 13u);
    CHECK_EQ(std::string(out), std::string("\\\\server\\up\\f"));

    CHECK_EQ(path_build_absolute(out, sizeof out, "..\\up\\f", "\\root"), 5u);
    CHECK_EQ(std::string(out), std::string("\\up\\f"));

    CHECK_EQ(path_build_absolute(out, sizeof out, "..\\f", "relative\\dir"), 10u);
    CHECK_EQ(std::string(out), std::string("relative\\f"));
}

TEST_CASE(path_build_absolute_keeps_a_bare_drive_base)
{
    // A drive with no separator is not a prefix the removal pass can step over, so the reference leaves it.
    char out[64];
    CHECK_EQ(path_build_absolute(out, sizeof out, "..\\up\\file", "C:"), 13u);
    CHECK_EQ(std::string(out), std::string("C:\\..\\up\\file"));
}

TEST_CASE(path_build_absolute_rejects_a_small_buffer)
{
    char small[8];
    std::memset(small, 'x', sizeof small);
    CHECK_EQ(path_build_absolute(small, sizeof small, "file.nif", "C:\\Games\\FNV"), 0u);
    CHECK_EQ(std::string(small), std::string(""));

    CHECK_EQ(path_build_absolute(small, 0, "file.nif", "C:\\Games\\FNV"), 0u);
}

TEST_CASE(path_build_absolute_rejects_a_null_or_empty_base)
{
    char out[8];
    CHECK_EQ(path_build_absolute(out, sizeof out, "file.nif", nullptr), 0u);
    CHECK_EQ(std::string(out), std::string(""));

    // The reference reads base[-1] here; the port rejects the input instead.
    CHECK_EQ(path_build_absolute(out, sizeof out, "file.nif", ""), 0u);
    CHECK_EQ(std::string(out), std::string(""));
}