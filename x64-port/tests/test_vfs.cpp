#include "test_support.hpp"
#include "vfs.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
struct TempTree
{
    std::filesystem::path root;
    TempTree()
    {
        root = std::filesystem::temp_directory_path() /
               ("fnv64-vfs-" + std::to_string(static_cast<unsigned long long>(std::rand())));
        std::filesystem::create_directories(root);
    }
    ~TempTree()
    {
        std::error_code code;
        std::filesystem::remove_all(root, code);
    }
    std::filesystem::path write(const std::string& relative, const std::string& text)
    {
        const auto path = root / std::filesystem::u8path(relative);
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
        return path;
    }
};
} // namespace

TEST_CASE(vfs_reads_a_loose_file)
{
    TempTree tree;
    tree.write("menus\\tutorial_menu.xml", "<menu/>");
    VirtualFileSystem vfs;
    std::string error;
    CHECK(vfs.add_loose_root(tree.root.string(), error));

    const auto bytes = vfs.read("menus/tutorial_menu.xml", error);
    CHECK(bytes.has_value());
    CHECK_EQ(std::string(bytes->begin(), bytes->end()), std::string("<menu/>"));
    CHECK(vfs.exists("menus\\tutorial_menu.xml"));
    CHECK_EQ(vfs.loose_roots(), 1u);
}

TEST_CASE(vfs_later_roots_shadow_earlier_ones)
{
    // "Last loaded wins" is the engine's rule, so the same holds for successive loose roots.
    TempTree first;
    TempTree second;
    first.write("data\\file.txt", "first");
    second.write("data\\file.txt", "second");

    VirtualFileSystem vfs;
    std::string error;
    CHECK(vfs.add_loose_root(first.root.string(), error));
    CHECK(vfs.add_loose_root(second.root.string(), error));

    const auto bytes = vfs.read("data/file.txt", error);
    CHECK(bytes.has_value());
    CHECK_EQ(std::string(bytes->begin(), bytes->end()), std::string("second"));
}

TEST_CASE(vfs_reports_a_missing_file)
{
    TempTree tree;
    VirtualFileSystem vfs;
    std::string error;
    CHECK(vfs.add_loose_root(tree.root.string(), error));

    const auto bytes = vfs.read("nope/missing.txt", error);
    CHECK_EQ(bytes.has_value(), false);
    CHECK(error.find("not found") != std::string::npos);
    CHECK_EQ(vfs.exists("nope/missing.txt"), false);
}

TEST_CASE(vfs_rejects_bad_inputs)
{
    VirtualFileSystem vfs;
    std::string error;

    CHECK_EQ(vfs.add_loose_root("", error), false);
    CHECK(!error.empty());

    error.clear();
    const auto missing = (std::filesystem::temp_directory_path() / "fnv64-vfs-does-not-exist").string();
    CHECK_EQ(vfs.add_loose_root(missing, error), false);
    CHECK(!error.empty());

    error.clear();
    CHECK_EQ(vfs.add_archive(missing + ".bsa", error), false);
    CHECK(!error.empty());
}
