#include "plugin_header.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace
{
void append_subrecord(std::vector<std::uint8_t>& payload, const char* type, const std::string& data)
{
    for (int i = 0; i < 4; ++i)
        payload.push_back(static_cast<std::uint8_t>(type[i]));
    const auto size = static_cast<std::uint16_t>(data.size());
    payload.push_back(static_cast<std::uint8_t>(size));
    payload.push_back(static_cast<std::uint8_t>(size >> 8));
    payload.insert(payload.end(), data.begin(), data.end());
}

void append_bytes(std::vector<std::uint8_t>& payload, const std::string& bytes)
{
    payload.insert(payload.end(), bytes.begin(), bytes.end());
}
} // namespace

TEST_CASE(plugin_subrecords_report_types_sizes_and_offsets)
{
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "EDID", "Test");
    append_subrecord(payload, "MAST", "AB");

    const auto index = index_plugin_subrecords(payload);
    CHECK(index.error.empty());
    CHECK_EQ(index.fields.size(), 2u);
    CHECK_EQ(std::string(index.fields[0].type.data(), 4), std::string("EDID"));
    CHECK_EQ(index.fields[0].payloadOffset, 6);
    CHECK_EQ(index.fields[0].payloadSize, 4);
    CHECK_EQ(std::string(index.fields[1].type.data(), 4), std::string("MAST"));
    CHECK_EQ(index.fields[1].payloadOffset, 16);
    CHECK_EQ(index.fields[1].payloadSize, 2);
}

TEST_CASE(plugin_subrecords_reject_a_truncated_header)
{
    std::vector<std::uint8_t> payload{'E', 'D', 'I', 'D', 4, 0};
    const auto index = index_plugin_subrecords(payload);
    CHECK(!index.error.empty());
}

TEST_CASE(plugin_subrecords_reject_a_payload_past_the_end)
{
    std::vector<std::uint8_t> payload{'E', 'D', 'I', 'D', 8, 0, 'a', 'b'};
    const auto index = index_plugin_subrecords(payload);
    CHECK(!index.error.empty());
}

TEST_CASE(plugin_subrecords_apply_an_extended_size_to_the_following_field)
{
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "XXXX", std::string("\x08\x00\x00\x00", 4));   // next subrecord is 8 bytes
    append_subrecord(payload, "DATA", "01234567");

    const auto index = index_plugin_subrecords(payload);
    CHECK(index.error.empty());
    CHECK_EQ(index.fields.size(), 1u);
    CHECK_EQ(std::string(index.fields[0].type.data(), 4), std::string("DATA"));
    CHECK_EQ(index.fields[0].payloadOffset, 16);
    CHECK_EQ(index.fields[0].payloadSize, 8);
}

TEST_CASE(plugin_subrecords_reject_a_second_extended_size)
{
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "XXXX", std::string("\x02\x00\x00\x00", 4));
    append_subrecord(payload, "XXXX", std::string("\x02\x00\x00\x00", 4));
    CHECK(!index_plugin_subrecords(payload).error.empty());
}

TEST_CASE(plugin_subrecords_reject_a_malformed_extended_size)
{
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "XXXX", std::string("\x01\x00\x00", 3));   // the size value must be four bytes
    CHECK(!index_plugin_subrecords(payload).error.empty());
}

TEST_CASE(plugin_form_id_stays_32_bits)
{
    static_assert(sizeof(FormId) == 4, "serialized FormIDs remain 32-bit");
    CHECK_EQ(sizeof(FormId), 4);
}

TEST_CASE(game_setting_decodes_signed_values_and_owns_strings)
{
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "EDID", std::string("iFixture", 9));
    append_subrecord(payload, "DATA", std::string("\xfe\xff\xff\xff", 4));
    const auto integer = decode_game_setting(payload);
    CHECK(integer.error.empty());
    CHECK_EQ(std::get<std::int32_t>(integer.value), -2);

    payload.clear();
    append_subrecord(payload, "EDID", std::string("SFixture", 9));
    append_subrecord(payload, "DATA", std::string("text", 5));
    const auto setting = decode_game_setting(payload);
    payload.assign(payload.size(), 0);
    CHECK(setting.error.empty());
    CHECK_EQ(setting.key, std::string("SFixture"));
    CHECK_EQ(std::get<std::string>(setting.value), std::string("text"));
}

TEST_CASE(game_setting_rejects_a_short_number_and_unterminated_string)
{
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "EDID", std::string("fFixture", 9));
    append_subrecord(payload, "DATA", "123");
    CHECK(!decode_game_setting(payload).error.empty());
    payload.clear();
    append_subrecord(payload, "EDID", std::string("sFixture", 9));
    append_subrecord(payload, "DATA", "text");
    CHECK(!decode_game_setting(payload).error.empty());
}
