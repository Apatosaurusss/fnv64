#include "save_change_writer.hpp"

#include "test_support.hpp"

#include <cstdint>
#include <string>
#include <vector>

TEST_CASE(save_change_stat_writes_header_and_form_flags)
{
    std::vector<std::uint8_t> out;
    CHECK(write_stat_change(out, 0, 0x1, 0x8));

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x17,
                                             0x1b, 0x05, 0x08, 0x00, 0x00, 0x00, 0x7c};
    CHECK_EQ(out.size(), 15u);
    CHECK(out == expected);
}

TEST_CASE(save_change_misc_writes_both_fields)
{
    std::vector<std::uint8_t> out;
    CHECK(write_misc_change(out, 5, 0x3, 0x11223344u, 0xaabbccddu));

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x05, 0x03, 0x00, 0x00, 0x00, 0x16, 0x1b, 0x0a,
                                             0x44, 0x33, 0x22, 0x11, 0x7c, 0xdd, 0xcc, 0xbb, 0xaa, 0x7c};
    CHECK_EQ(out.size(), 20u);
    CHECK(out == expected);
}

TEST_CASE(save_change_ligh_writes_both_fields)
{
    std::vector<std::uint8_t> out;
    CHECK(write_ligh_change(out, 2, 0x3, 0x100u, 7u));

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00, 0x15, 0x1b, 0x0a,
                                             0x00, 0x01, 0x00, 0x00, 0x7c, 0x07, 0x00, 0x00, 0x00, 0x7c};
    CHECK_EQ(out.size(), 20u);
    CHECK(out == expected);
}

TEST_CASE(save_change_acti_writes_name_with_both_separators)
{
    std::vector<std::uint8_t> out;
    CHECK(write_acti_change(out, 7, 0x4, 0, "Test Name"));

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x07, 0x04, 0x00, 0x00, 0x00, 0x0c, 0x1b, 0x0d, 0x09, 0x00,
                                             0x7c, 'T',  'e',  's',  't',  ' ',  'N',  'a',  'm',  'e',  0x7c};
    CHECK_EQ(out.size(), 23u);
    CHECK(out == expected);
}

TEST_CASE(save_change_acti_writes_flags_then_name)
{
    std::vector<std::uint8_t> out;
    CHECK(write_acti_change(out, 0, 0x5, 0x800u, "Lamp"));

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x0c, 0x1b, 0x0d, 0x00, 0x08,
                                             0x00, 0x00, 0x7c, 0x04, 0x00, 0x7c, 'L',  'a',  'm',  'p',  0x7c};
    CHECK_EQ(out.size(), 23u);
    CHECK(out == expected);
}

TEST_CASE(save_change_created_form_sets_high_form_id_bit)
{
    std::vector<std::uint8_t> out;
    CHECK(write_stat_change(out, 0x800000, 0x1, 0x100));

    const std::vector<std::uint8_t> expected{0x80, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x17,
                                             0x1b, 0x05, 0x00, 0x01, 0x00, 0x00, 0x7c};
    CHECK_EQ(out.size(), 15u);
    CHECK(out == expected);
}

TEST_CASE(save_change_long_acti_name_uses_two_byte_length)
{
    const std::string name(300, 'a');
    std::vector<std::uint8_t> out;
    CHECK(write_acti_change(out, 0, 0x4, 0, name));

    // 9-byte header, two-byte length, then 2 + 1 + 300 + 1 payload bytes.
    CHECK_EQ(out.size(), 315u);
    CHECK_EQ(out[7], 0x4c); // size kind 1 above ACTI's compact index 12.
    CHECK_EQ(out[9], 0x30); // 304 = 0x0130, little-endian.
    CHECK_EQ(out[10], 0x01);
    CHECK_EQ(out[11], 0x2c); // 300 = 0x012c, little-endian.
    CHECK_EQ(out[12], 0x01);
    CHECK_EQ(out[13], 0x7c);
    for (std::size_t i = 0; i < name.size(); ++i)
        CHECK_EQ(out[14 + i], static_cast<std::uint8_t>(name[i]));
    CHECK_EQ(out.back(), 0x7c);
}

TEST_CASE(save_change_length_width_switches_at_0xff)
{
    std::vector<std::uint8_t> out;
    CHECK(write_acti_change(out, 0, 0x4, 0, std::string(251, 'b')));
    CHECK_EQ(out.size(), 9u + 1u + 255u);
    CHECK_EQ(out[7], 0x0c);
    CHECK_EQ(out[9], 0xff);

    out.clear();
    CHECK(write_acti_change(out, 0, 0x4, 0, std::string(252, 'b')));
    CHECK_EQ(out.size(), 9u + 2u + 256u);
    CHECK_EQ(out[7], 0x4c);
    CHECK_EQ(out[9], 0x00);
    CHECK_EQ(out[10], 0x01);
}

TEST_CASE(save_change_omits_records_without_applicable_flags)
{
    std::vector<std::uint8_t> out{0xaa};
    CHECK(!write_stat_change(out, 0, 0x2, 0x8));
    CHECK(!write_misc_change(out, 0, 0x4, 0x8, 1));
    CHECK(!write_ligh_change(out, 0, 0x8, 0x8, 1));
    CHECK(!write_acti_change(out, 0, 0x2, 0x8, "Lamp"));
    CHECK_EQ(out.size(), 1u);
    CHECK_EQ(out[0], 0xaa);

    out.clear();
    CHECK(!write_stat_change(out, 0, 0, 0x8));
    CHECK(!write_misc_change(out, 0, 0, 0x8, 1));
    CHECK(!write_ligh_change(out, 0, 0, 0x8, 1));
    CHECK(!write_acti_change(out, 0, 0, 0x8, "Lamp"));
    CHECK(out.empty());
}


TEST_CASE(save_change_masks_unsupported_flags)
{
    // A phantom flag would make the header advertise a field that was never written, so the writer emits only the
    // bits its payload actually contains.
    {
        std::vector<std::uint8_t> out;
        CHECK_EQ(write_stat_change(out, 0, 0x2, 0x8), false);   // STAT has no value component
        CHECK(out.empty());
        CHECK(write_stat_change(out, 0, 0x7, 0x8));             // masked down to 0x1
        CHECK_EQ(out[3], 0x01u);
        CHECK_EQ(out.size(), 15u);
    }
    {
        std::vector<std::uint8_t> out;
        CHECK(write_misc_change(out, 1, 0x6, 0x8, 0x42));       // 0x4 (name) is not a MISC field
        CHECK_EQ(out[3], 0x02u);
        CHECK_EQ(out.size(), 15u);
        CHECK_EQ(out[9], 0x05u);                                 // one 5-byte field
    }
    {
        std::vector<std::uint8_t> out;
        CHECK_EQ(write_acti_change(out, 2, 0x2, 0x8, "Lamp"), false);
        CHECK(out.empty());
        CHECK(write_acti_change(out, 2, 0x6, 0x8, "Lamp"));     // masked down to 0x4
        CHECK_EQ(out[3], 0x04u);
        CHECK_EQ(out[9], 0x08u);                                 // name field only
    }
}
