#include "save_index.hpp"
#include "test_support.hpp"

#include <array>
#include <cstdint>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace
{
SaveChangeForm make_form(std::uint8_t lengthWidth, std::uint32_t payloadSize, std::uint8_t type, std::uint8_t version,
                         std::uint32_t changeFlags, PackedSaveRef reference)
{
    SaveChangeForm form{};
    form.payloadOffset = 0;
    form.payloadSize = payloadSize;
    form.changeFlags = changeFlags;
    form.reference = reference;
    form.type = type;
    form.version = version;
    form.lengthWidth = lengthWidth;
    return form;
}
} // namespace

TEST_CASE(save_change_header_encodes_one_byte_lengths)
{
    const auto encoded = encode_save_change_header(
        make_form(1, 0x7f, 0x0a, 5, 0x12345678, PackedSaveRef{0x01, 0x02, 0x03}));
    CHECK_EQ(encoded.size, 10);
    const std::array<std::uint8_t, 10> expected{0x01, 0x02, 0x03, 0x78, 0x56, 0x34, 0x12, 0x0a, 5, 0x7f};
    for (std::size_t i = 0; i < expected.size(); ++i)
        CHECK_EQ(encoded.bytes[i], expected[i]);
}

TEST_CASE(save_change_header_encodes_two_byte_lengths)
{
    const auto encoded = encode_save_change_header(
        make_form(2, 0x0102, 0x0a, 6, 0, PackedSaveRef{0, 0, 1}));
    CHECK_EQ(encoded.size, 11);
    CHECK_EQ(encoded.bytes[7], 0x40 | 0x0a);
    CHECK_EQ(encoded.bytes[8], 6);
    CHECK_EQ(encoded.bytes[9], 0x02);
    CHECK_EQ(encoded.bytes[10], 0x01);
}

TEST_CASE(save_change_header_encodes_four_byte_lengths)
{
    const auto encoded = encode_save_change_header(
        make_form(4, 0x01020304, 0x2a, 7, 0, PackedSaveRef{0, 0, 0}));
    CHECK_EQ(encoded.size, 13);
    CHECK_EQ(encoded.bytes[7], 0x80 | 0x2a);
    CHECK_EQ(encoded.bytes[9], 0x04);
    CHECK_EQ(encoded.bytes[10], 0x03);
    CHECK_EQ(encoded.bytes[11], 0x02);
    CHECK_EQ(encoded.bytes[12], 0x01);
}

TEST_CASE(save_change_header_rejects_values_that_do_not_fit)
{
    CHECK_EQ(encode_save_change_header(make_form(1, 0x100, 0, 0, 0, {})).size, 0);
    CHECK_EQ(encode_save_change_header(make_form(2, 0x10000, 0, 0, 0, {})).size, 0);
    CHECK_EQ(encode_save_change_header(make_form(1, 0, 0x40, 0, 0, {})).size, 0);
    CHECK_EQ(encode_save_change_header(make_form(3, 0, 0, 0, 0, {})).size, 0);
    CHECK_EQ(encode_save_change_header(make_form(0, 0, 0, 0, 0, {})).size, 0);
}

TEST_CASE(save_change_header_accepts_four_byte_lengths_at_the_limit)
{
    CHECK_EQ(encode_save_change_header(make_form(4, 0xffffffffu, 0x3f, 0xff, 0xffffffffu, {})).size, 13);
}

TEST_CASE(save_refs_pack_table_indexes_and_created_ids)
{
    CHECK_EQ(pack_save_ref(0).has_value(), true);
    CHECK_EQ(pack_save_ref(0).value()[2], 0);
    CHECK_EQ(pack_save_ref(1).value()[2], 1);
    // 0x7fffff is the largest index a 23-bit value can hold.
    CHECK_EQ(pack_save_ref(0x7fffff).value()[0], 0x7f);
    CHECK_EQ(pack_save_ref(0x7fffff).value()[1], 0xff);
    CHECK_EQ(pack_save_ref(0x7fffff).value()[2], 0xff);
    CHECK_EQ(pack_save_ref(0x800000).has_value(), false);
    CHECK_EQ(pack_save_ref(0x00ffffff).has_value(), false);
    // A created ID carries the 0xff prefix in the table and the 0x800000 flag in the three stored bytes.
    CHECK_EQ(pack_save_ref(0xff000001).value()[0], 0x80);
    CHECK_EQ(pack_save_ref(0xff000001).value()[2], 1);
    CHECK_EQ(pack_save_ref(0xff000000).value()[0], 0x80);
    CHECK_EQ(pack_save_ref(0xff800000).has_value(), false);
}

TEST_CASE(save_change_payloads_use_the_saved_id_index_and_share_a_byte_budget)
{
    struct Fixture
    {
        std::filesystem::path path = std::filesystem::temp_directory_path() /
            ("fnv64-save-payload-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        ~Fixture() { std::error_code ignored; std::filesystem::remove(path, ignored); }
    } fixture;

    // Fixed PC header, 1x1 screenshot, empty plugin block, location table.
    constexpr std::uint32_t pluginOffset = 99;
    constexpr std::uint32_t locations = pluginOffset + 6;
    constexpr std::uint32_t section = locations + 32;
    constexpr std::uint32_t formTable = section + 23;
    std::vector<std::uint8_t> file(formTable + 8);
    const auto put32 = [&](std::size_t offset, std::uint32_t value) {
        for (unsigned i = 0; i < 4; ++i)
            file[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
    };
    constexpr char signature[] = "FO3SAVEGAME";
    for (std::size_t i = 0; i < sizeof signature - 1; ++i)
        file[i] = signature[i];
    put32(11, 80);
    put32(15, 48);
    put32(85, 1);
    put32(90, 1);
    for (const auto offset : {19u, 84u, 89u, 94u, pluginOffset + 5})
        file[offset] = '|';
    put32(pluginOffset, 2);
    put32(locations, formTable);
    put32(locations + 12, section);
    put32(locations + 16, formTable);
    put32(locations + 28, 2);
    put32(formTable, 1);
    put32(formTable + 4, 0x800);

    // Two changes use packed table index 1, with one and two payload bytes.
    file[section + 2] = 1;
    file[section + 9] = 1;
    file[section + 10] = 0x42;
    file[section + 11 + 2] = 1;
    file[section + 11 + 9] = 2;
    file[section + 11 + 10] = 0x43;
    file[section + 11 + 11] = 0x44;
    {
        std::ofstream output(fixture.path, std::ios::binary);
        output.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
        output.close();
        CHECK(static_cast<bool>(output));
    }
    const auto path = fixture.path.u8string();
    const auto loaded = read_save_change_payloads(path, 0x800, 3);
    CHECK(loaded.error.empty());
    CHECK_EQ(loaded.changes.size(), 2u);
    CHECK_EQ(loaded.changes[0].form.payloadOffset, section + 10u);
    CHECK(loaded.changes[0].bytes == std::vector<std::uint8_t>{0x42});
    const std::vector<std::uint8_t> second{0x43, 0x44};
    CHECK(loaded.changes[1].bytes == second);
    const auto overBudget = read_save_change_payloads(path, 0x800, 2);
    CHECK(!overBudget.error.empty());
    CHECK(overBudget.changes.empty());
    const auto absent = read_save_change_payloads(path, 0x900, 0);
    CHECK(absent.error.empty());
    CHECK(absent.changes.empty());
}
