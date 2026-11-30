#include "load_order.hpp"
#include "test_support.hpp"

#include <string>
#include <vector>

namespace
{
std::vector<std::string> list(std::initializer_list<const char*> names)
{
    std::vector<std::string> result;
    for (const char* name : names)
        result.emplace_back(name);
    return result;
}
} // namespace

TEST_CASE(plugin_list_reads_the_engine_format)
{
    const auto result = parse_plugin_list(
        "# This file is used by Fallout: New Vegas\r\n"
        "\r\n"
        "FalloutNV.esm\r\n"
        "DeadMoney.esm\r\n"
        "  \r\n"
        "  CaravanPack.esm  \r\n");

    CHECK(result.valid);
    CHECK_EQ(result.plugins.size(), 3u);
    CHECK_EQ(result.plugins[0], std::string("FalloutNV.esm"));
    CHECK_EQ(result.plugins[1], std::string("DeadMoney.esm"));
    // Surrounding whitespace is trimmed, so the name can be matched against a filename.
    CHECK_EQ(result.plugins[2], std::string("CaravanPack.esm"));
}

TEST_CASE(plugin_list_honours_asterisks_when_present)
{
    // A mod manager writes every plugin and stars the enabled ones. Mixing the two styles would activate the disabled
    // half, so one asterisk anywhere switches the whole file to starred semantics.
    const auto result = parse_plugin_list(
        "*FalloutNV.esm\n"
        "*DeadMoney.esm\n"
        "HonestHearts.esm\n");

    CHECK_EQ(result.plugins.size(), 2u);
    CHECK_EQ(result.plugins[0], std::string("FalloutNV.esm"));
    CHECK_EQ(result.plugins[1], std::string("DeadMoney.esm"));
}

TEST_CASE(plugin_list_accepts_a_byte_order_mark)
{
    const auto result = parse_plugin_list("\xEF\xBB\xBF" "FalloutNV.esm\n");
    CHECK_EQ(result.plugins.size(), 1u);
    CHECK_EQ(result.plugins[0], std::string("FalloutNV.esm"));
}

TEST_CASE(archive_list_is_read_from_the_ini_section)
{
    const std::string ini =
        "[General]\n"
        "SCharGenQuest=0010F7BA\n"
        "[Archive]\n"
        "SArchiveList=Fallout - Textures.bsa, Fallout - Textures2.bsa,  Fallout - Misc.bsa\n"
        "bUseBSA=1\n";

    const auto archives = parse_archive_list(ini);
    CHECK_EQ(archives.size(), 3u);
    CHECK_EQ(archives[0], std::string("Fallout - Textures.bsa"));
    CHECK_EQ(archives[2], std::string("Fallout - Misc.bsa"));

    CHECK_EQ(parse_archive_list("[General]\nbUseBSA=1\n").size(), 0u);
}

TEST_CASE(load_order_puts_ini_archives_before_plugin_archives)
{
    // The retail layout: six core archives in the INI, then each DLC's own archives loaded with its plugin.
    const auto ini = list({"Fallout - Textures.bsa", "Fallout - Meshes.bsa", "Fallout - Sound.bsa"});
    const std::vector<LoadOrderPlugin> plugins = {
        {"FalloutNV.esm", false},     // no masters, so no `Fallout*.bsa` glob
        {"DeadMoney.esm", true},
        {"HonestHearts.esm", true},
    };
    const auto data = list({"Fallout - Textures.bsa", "Fallout - Meshes.bsa", "Fallout - Sound.bsa",
                            "Update.bsa", "DeadMoney - Main.bsa", "DeadMoney - Sounds.bsa",
                            "HonestHearts - Main.bsa", "Fallout - Voices1.bsa"});

    const auto order = resolve_load_order(ini, plugins, data);

    CHECK_EQ(order.archives.size(), 7u);
    CHECK_EQ(order.archives[0], std::string("Fallout - Textures.bsa"));
    CHECK_EQ(order.archives[1], std::string("Fallout - Meshes.bsa"));
    CHECK_EQ(order.archives[2], std::string("Fallout - Sound.bsa"));
    // Update.bsa is loaded unconditionally and sits between the INI list and the plugin archives.
    CHECK_EQ(order.archives[3], std::string("Update.bsa"));
    // The DLC's own archives come next, and the base game's unlisted `Voices1.bsa` is not pulled in by FalloutNV.esm.
    CHECK_EQ(order.archives[4], std::string("DeadMoney - Main.bsa"));
    CHECK_EQ(order.archives[5], std::string("DeadMoney - Sounds.bsa"));
    CHECK_EQ(order.archives[6], std::string("HonestHearts - Main.bsa"));
    CHECK_EQ(order.missing.size(), 0u);
}

TEST_CASE(load_order_reports_a_missing_ini_archive_and_deduplicates)
{
    // An archive that is both in the INI and matched by a plugin glob keeps its earlier position, because the engine
    // checks FindArchiveByName before loading and first registration wins.
    const auto ini = list({"Fallout - Textures.bsa", "Missing.bsa"});
    const std::vector<LoadOrderPlugin> plugins = {
        {"FalloutNV.esm", false},
        {"DeadMoney.esm", true},
    };
    const auto data = list({"Fallout - Textures.bsa", "DeadMoney - Main.bsa"});

    const auto order = resolve_load_order(ini, plugins, data);
    CHECK_EQ(order.archives.size(), 2u);
    CHECK_EQ(order.archives[0], std::string("Fallout - Textures.bsa"));
    CHECK_EQ(order.archives[1], std::string("DeadMoney - Main.bsa"));
    CHECK_EQ(order.missing.size(), 1u);
    CHECK_EQ(order.missing[0], std::string("Missing.bsa"));

    const auto repeatedIni = list({"Fallout - Textures.bsa", "fallout - textures.BSA"});
    const auto repeated = resolve_load_order(repeatedIni, {}, data);
    CHECK_EQ(repeated.archives.size(), 1u);
}
