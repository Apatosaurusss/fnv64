#include "save_change_writer.hpp"

#include "save_index.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

TEST_CASE(save_change_stat_writes_header_and_form_flags)
{
    std::vector<std::uint8_t> out;
    CHECK(write_stat_change(out, 0, 0x1, 0x8) == SaveChangeWriteResult::Written);

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x17,
                                             0x1b, 0x05, 0x08, 0x00, 0x00, 0x00, 0x7c};
    CHECK_EQ(out.size(), 15u);
    CHECK(out == expected);
}

TEST_CASE(save_change_misc_writes_both_fields)
{
    std::vector<std::uint8_t> out;
    CHECK(write_misc_change(out, 5, 0x3, 0x11223344u, 0xaabbccddu) == SaveChangeWriteResult::Written);

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x05, 0x03, 0x00, 0x00, 0x00, 0x16, 0x1b, 0x0a,
                                             0x44, 0x33, 0x22, 0x11, 0x7c, 0xdd, 0xcc, 0xbb, 0xaa, 0x7c};
    CHECK_EQ(out.size(), 20u);
    CHECK(out == expected);
}

TEST_CASE(save_change_ligh_writes_both_fields)
{
    std::vector<std::uint8_t> out;
    CHECK(write_ligh_change(out, 2, 0x3, 0x100u, 7u) == SaveChangeWriteResult::Written);

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00, 0x15, 0x1b, 0x0a,
                                             0x00, 0x01, 0x00, 0x00, 0x7c, 0x07, 0x00, 0x00, 0x00, 0x7c};
    CHECK_EQ(out.size(), 20u);
    CHECK(out == expected);
}

TEST_CASE(save_change_acti_writes_name_with_both_separators)
{
    std::vector<std::uint8_t> out;
    CHECK(write_acti_change(out, 7, 0x4, 0, "Test Name") == SaveChangeWriteResult::Written);

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x07, 0x04, 0x00, 0x00, 0x00, 0x0c, 0x1b, 0x0d, 0x09, 0x00,
                                             0x7c, 'T',  'e',  's',  't',  ' ',  'N',  'a',  'm',  'e',  0x7c};
    CHECK_EQ(out.size(), 23u);
    CHECK(out == expected);
}

TEST_CASE(save_change_acti_writes_flags_then_name)
{
    std::vector<std::uint8_t> out;
    CHECK(write_acti_change(out, 0, 0x5, 0x800u, "Lamp") == SaveChangeWriteResult::Written);

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x0c, 0x1b, 0x0d, 0x00, 0x08,
                                             0x00, 0x00, 0x7c, 0x04, 0x00, 0x7c, 'L',  'a',  'm',  'p',  0x7c};
    CHECK_EQ(out.size(), 23u);
    CHECK(out == expected);
}

TEST_CASE(save_change_refr_writes_form_flags_then_scale)
{
    std::vector<std::uint8_t> out;
    CHECK(write_refr_change(out, 5, 0x11, 0x11223344u, 1.5f) == SaveChangeWriteResult::Written);

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x05, 0x11, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x0a,
                                             0x44, 0x33, 0x22, 0x11, 0x7c, 0x00, 0x00, 0xc0, 0x3f, 0x7c};
    CHECK(out == expected);
}

TEST_CASE(save_change_refr_rejects_unported_payload_flags)
{
    std::vector<std::uint8_t> out;
    CHECK(write_refr_change(out, 5, 0, 0, 1.0f) == SaveChangeWriteResult::Omitted);
    CHECK(write_refr_change(out, 5, 0x20, 0, 1.0f) == SaveChangeWriteResult::Unsupported);
    CHECK(out.empty());
}

TEST_CASE(save_change_refr_keeps_header_only_state_flags_without_payload)
{
    std::vector<std::uint8_t> out;
    CHECK(write_refr_change(out, 5, 0x00600000, 0, 1.0f) == SaveChangeWriteResult::Written);
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x05, 0x00, 0x00, 0x60, 0x00, 0x00, 0x1b, 0x00};
    CHECK(out == expected);
}

TEST_CASE(save_change_faction_writes_fields_in_reference_order)
{
    SavedFactionChange faction;
    faction.rawBaseFlags = 0x40000021u;
    faction.reactions = std::vector<SavedFactionReaction>{{PackedSaveRef{0, 0, 1}, -2, 3}};
    faction.reactionCountWidth = 1;
    faction.factionFlags = 0x2au;
    faction.crimeCounts = std::array<std::int32_t, 2>{7, -1};

    std::vector<std::uint8_t> out;
    CHECK(write_faction_change(out, 9, 0x80000007u, faction) == SaveChangeWriteResult::Written);
    const std::vector<std::uint8_t> expected{
        0x00, 0x00, 0x09, 0x07, 0x00, 0x00, 0x80, 0x22, 0x1b, 0x24,
        0x21, 0x00, 0x00, 0x40, 0x7c,
        0x04, 0x7c, 0x00, 0x00, 0x01, 0x7c,
        0xfe, 0xff, 0xff, 0xff, 0x7c, 0x03, 0x00, 0x00, 0x00, 0x7c,
        0x2a, 0x00, 0x00, 0x00, 0x7c,
        0x07, 0x00, 0x00, 0x00, 0x7c, 0xff, 0xff, 0xff, 0xff, 0x7c,
    };
    CHECK(out == expected);
}

TEST_CASE(save_change_faction_rejects_flags_payload_mismatch)
{
    SavedFactionChange faction;
    faction.rawBaseFlags = 0x20;
    std::vector<std::uint8_t> out;
    CHECK(write_faction_change(out, 1, 0x5u, faction) == SaveChangeWriteResult::Unsupported);
    CHECK(out.empty());
}

TEST_CASE(save_change_created_form_sets_high_form_id_bit)
{
    std::vector<std::uint8_t> out;
    CHECK(write_stat_change(out, 0x800000, 0x1, 0x100) == SaveChangeWriteResult::Written);

    const std::vector<std::uint8_t> expected{0x80, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x17,
                                             0x1b, 0x05, 0x00, 0x01, 0x00, 0x00, 0x7c};
    CHECK_EQ(out.size(), 15u);
    CHECK(out == expected);
}

TEST_CASE(save_change_long_acti_name_uses_two_byte_length)
{
    const std::string name(300, 'a');
    std::vector<std::uint8_t> out;
    CHECK(write_acti_change(out, 0, 0x4, 0, name) == SaveChangeWriteResult::Written);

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
    CHECK(write_acti_change(out, 0, 0x4, 0, std::string(251, 'b')) == SaveChangeWriteResult::Written);
    CHECK_EQ(out.size(), 9u + 1u + 255u);
    CHECK_EQ(out[7], 0x0c);
    CHECK_EQ(out[9], 0xff);

    out.clear();
    CHECK(write_acti_change(out, 0, 0x4, 0, std::string(252, 'b')) == SaveChangeWriteResult::Written);
    CHECK_EQ(out.size(), 9u + 2u + 256u);
    CHECK_EQ(out[7], 0x4c);
    CHECK_EQ(out[9], 0x00);
    CHECK_EQ(out[10], 0x01);
}

TEST_CASE(save_change_omits_records_without_applicable_flags)
{
    std::vector<std::uint8_t> out{0xaa};
    CHECK(write_stat_change(out, 0, 0x2, 0x8) == SaveChangeWriteResult::Unsupported);
    CHECK(write_misc_change(out, 0, 0x4, 0x8, 1) == SaveChangeWriteResult::Unsupported);
    CHECK(write_ligh_change(out, 0, 0x8, 0x8, 1) == SaveChangeWriteResult::Unsupported);
    CHECK(write_acti_change(out, 0, 0x2, 0x8, "Lamp") == SaveChangeWriteResult::Unsupported);
    CHECK_EQ(out.size(), 1u);
    CHECK_EQ(out[0], 0xaa);

    out.clear();
    CHECK(write_stat_change(out, 0, 0, 0x8) == SaveChangeWriteResult::Omitted);
    CHECK(write_misc_change(out, 0, 0, 0x8, 1) == SaveChangeWriteResult::Omitted);
    CHECK(write_ligh_change(out, 0, 0, 0x8, 1) == SaveChangeWriteResult::Omitted);
    CHECK(write_acti_change(out, 0, 0, 0x8, "Lamp") == SaveChangeWriteResult::Omitted);
    CHECK(out.empty());
}


TEST_CASE(save_change_writers_reject_unsupported_flags)
{
    {
        std::vector<std::uint8_t> out;
        CHECK(write_stat_change(out, 0, 0x2, 0x8) == SaveChangeWriteResult::Unsupported); // no value component
        CHECK(out.empty());
        CHECK(write_stat_change(out, 0, 0x3, 0x8) == SaveChangeWriteResult::Unsupported); // do not strip unknown bit
        CHECK(out.empty());
    }
    {
        std::vector<std::uint8_t> out;
        CHECK(write_misc_change(out, 1, 0x6, 0x8, 0x42) == SaveChangeWriteResult::Unsupported);
        CHECK(out.empty());
    }
    {
        std::vector<std::uint8_t> out;
        CHECK(write_acti_change(out, 2, 0x2, 0x8, "Lamp") == SaveChangeWriteResult::Unsupported);
        CHECK(out.empty());
        CHECK(write_acti_change(out, 2, 0x6, 0x8, "Lamp") == SaveChangeWriteResult::Unsupported);
        CHECK(out.empty());
    }
}

namespace
{
void set_location_field(std::vector<std::uint8_t>& location, std::size_t offset, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        location[offset + shift / 8] = static_cast<std::uint8_t>(value >> shift);
}

std::uint32_t get_location_field(const std::vector<std::uint8_t>& location, std::size_t offset)
{
    return static_cast<std::uint32_t>(location[offset]) |
           (static_cast<std::uint32_t>(location[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(location[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(location[offset + 3]) << 24);
}

SaveChangeSection make_section(std::uint32_t start, std::uint32_t end)
{
    SaveChangeSection section;
    section.location.assign(110, 0);
    set_location_field(section.location, 0x00, 0x200);
    set_location_field(section.location, 0x04, 0x300);
    set_location_field(section.location, 0x0c, start);
    set_location_field(section.location, 0x10, end);
    return section;
}

const std::vector<SaveChangeRecord>& four_type_records()
{
    static const std::vector<SaveChangeRecord> records{
        {23, 0, 0x1, 0x8, 0, {}},
        {22, 5, 0x3, 0x11223344u, 0xaabbccddu, {}},
        {21, 2, 0x3, 0x100u, 7u, {}},
        {12, 7, 0x4, 0, 0, "Test Name"},
    };
    return records;
}
} // namespace

// Expected bytes are hand-written, not copied from the writers: STAT 15 + MISC 20 + LIGH 20 + ACTI 23 = 78 (0x4e).
TEST_CASE(save_change_section_hand_bytes_cover_all_four_types)
{
    auto section = make_section(0x100, 0x100);
    CHECK(assemble_save_change_section(section, 0x100, four_type_records()));

    const std::vector<std::uint8_t> expected{
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x17, 0x1b, 0x05, 0x08, 0x00, 0x00, 0x00, 0x7c,
        0x00, 0x00, 0x05, 0x03, 0x00, 0x00, 0x00, 0x16, 0x1b, 0x0a, 0x44, 0x33, 0x22, 0x11, 0x7c,
        0xdd, 0xcc, 0xbb, 0xaa, 0x7c,
        0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00, 0x15, 0x1b, 0x0a, 0x00, 0x01, 0x00, 0x00, 0x7c,
        0x07, 0x00, 0x00, 0x00, 0x7c,
        0x00, 0x00, 0x07, 0x04, 0x00, 0x00, 0x00, 0x0c, 0x1b, 0x0d, 0x09, 0x00, 0x7c,
        'T', 'e', 's', 't', ' ', 'N', 'a', 'm', 'e', 0x7c,
    };
    CHECK_EQ(section.bytes.size(), 78u);
    CHECK(section.bytes == expected);
    CHECK_EQ(section.count, 4u);
    CHECK(section.error.empty());

    // The section grew by 0x4e, so the two later offsets shift by the same amount.
    CHECK_EQ(get_location_field(section.location, 0x0c), 0x100u);
    CHECK_EQ(get_location_field(section.location, 0x10), 0x14eu);
    CHECK_EQ(get_location_field(section.location, 0x1c), 4u);
    CHECK_EQ(get_location_field(section.location, 0x00), 0x24eu);
    CHECK_EQ(get_location_field(section.location, 0x04), 0x34eu);
}

TEST_CASE(save_change_section_writes_refr_scale_and_flags)
{
    auto section = make_section(0x100, 0x100);
    const std::vector<SaveChangeRecord> records{{0, 9, 0x11, 0x11223344u, 0, {}, 1.5f}};
    CHECK(assemble_save_change_section(section, 0x100, records));
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x09, 0x11, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x0a,
                                             0x44, 0x33, 0x22, 0x11, 0x7c, 0x00, 0x00, 0xc0, 0x3f, 0x7c};
    CHECK(section.bytes == expected);
    CHECK_EQ(section.count, 1u);
    CHECK_EQ(get_location_field(section.location, 0x10), 0x114u);
}

TEST_CASE(save_change_section_assembles_faction_payload)
{
    SavedFactionChange faction;
    faction.rawBaseFlags = 0x40000021u;
    faction.reactions = std::vector<SavedFactionReaction>{};
    faction.reactionCountWidth = 1;
    faction.factionFlags = 0x2au;
    faction.crimeCounts = std::array<std::int32_t, 2>{7, -1};
    auto section = make_section(0x100, 0x100);
    const std::vector<SaveChangeRecord> records{{34, 9, 0x80000007u, 0, 0, {}, 1.0f, &faction}};
    CHECK(assemble_save_change_section(section, 0x100, records));
    CHECK_EQ(section.count, 1u);
    CHECK_EQ(section.bytes[7], 0x22u);
    CHECK_EQ(section.bytes[9], 0x16u);
    CHECK_EQ(get_location_field(section.location, 0x10), 0x120u);
}

TEST_CASE(save_change_section_round_trips_through_the_header_encoder)
{
    auto section = make_section(0x100, 0x100);
    CHECK(assemble_save_change_section(section, 0x100, four_type_records()));

    std::size_t at = 0;
    for (std::uint32_t i = 0; i < section.count; ++i)
    {
        CHECK(at + 9 <= section.bytes.size());
        SaveChangeForm form{};
        form.reference = {section.bytes[at], section.bytes[at + 1], section.bytes[at + 2]};
        form.changeFlags = static_cast<std::uint32_t>(section.bytes[at + 3]) |
                           (static_cast<std::uint32_t>(section.bytes[at + 4]) << 8) |
                           (static_cast<std::uint32_t>(section.bytes[at + 5]) << 16) |
                           (static_cast<std::uint32_t>(section.bytes[at + 6]) << 24);
        form.type = section.bytes[at + 7] & 0x3fu;
        form.version = section.bytes[at + 8];
        const auto width = static_cast<unsigned>(1u << (section.bytes[at + 7] >> 6));
        form.lengthWidth = static_cast<std::uint8_t>(width);
        CHECK(at + 9 + width <= section.bytes.size());
        form.payloadSize = 0;
        for (unsigned shift = 0; shift < 8 * width; shift += 8)
            form.payloadSize |= static_cast<std::uint32_t>(section.bytes[at + 9 + shift / 8]) << shift;

        const auto encoded = encode_save_change_header(form);
        CHECK_EQ(encoded.size, 9u + width);
        CHECK(std::equal(encoded.bytes.begin(), encoded.bytes.begin() + encoded.size,
                         section.bytes.begin() + at));
        at += encoded.size + form.payloadSize;
    }
    CHECK_EQ(at, section.bytes.size());
}

TEST_CASE(save_ref_resolution_covers_null_table_created_and_absent)
{
    const std::vector<std::uint32_t> table{0x00000100u, 0x00000200u, 0x00000100u};
    CHECK(resolve_save_ref(table, 0) == 0u);
    CHECK(resolve_save_ref(table, 0x100u) == 1u);  // duplicate: the first table slot is canonical
    CHECK(resolve_save_ref(table, 0x200u) == 2u);
    CHECK(!resolve_save_ref(table, 0x300u));
    CHECK(resolve_save_ref(table, 0xff000001u) == 0x800001u);
    CHECK(resolve_save_ref(table, 0xff000000u) == 0x800000u);
    CHECK(resolve_save_ref(table, 0xff7fffffu) == 0xffffffu);
    // A local value of 0x800000 or above cannot fit the created encoding, so it is an ordinary table lookup.
    CHECK(!resolve_save_ref(table, 0xff800001u));
    const std::vector<std::uint32_t> overflowLocal{0xff800001u};
    CHECK(resolve_save_ref(overflowLocal, 0xff800001u) == 1u);
}

TEST_CASE(save_numeric_reference_matches_three_byte_set_numeric_id)
{
    SaveNumericIdMap ids;
    CHECK_EQ(resolve_save_numeric_ref(ids, 0, false).value(), 0u);

    // Unknown IDs receive stable map indices; existing IDs pass through then serialize their low 24 bits.
    CHECK_EQ(resolve_save_numeric_ref(ids, 0x02001234u, false).value(), 1u);
    CHECK_EQ(resolve_save_numeric_ref(ids, 0x02001234u, false).value(), 1u);
    CHECK_EQ(resolve_save_numeric_ref(ids, 0x03005678u, true).value(), 0x005678u);

    // Existing save-created forms carry the reference's 0x800000 marker after SetNumericID.
    CHECK_EQ(resolve_save_numeric_ref(ids, 0xff000123u, true).value(), 0x800123u);
}

TEST_CASE(save_ref_resolution_stops_at_the_23_bit_table_index_boundary)
{
    std::vector<std::uint32_t> table;
    table.reserve(0x800000);
    table.assign(0x7fffff, 0x11111111u);
    table[0x7ffffeu] = 0x22222222u;
    CHECK(resolve_save_ref(table, 0x22222222u) == 0x7fffffu);
    CHECK(!resolve_save_ref(table, 0x33333333u));

    // Index 0x7fffff would encode as 0x800000, which the reader would treat as a created reference.
    table.push_back(0x33333333u);
    CHECK(!resolve_save_ref(table, 0x33333333u));
}

TEST_CASE(save_change_section_skips_records_the_writer_omits)
{
    auto section = make_section(0x100, 0x100);
    const std::vector<SaveChangeRecord> records{
        {23, 0, 0, 0x8, 0, {}},                                     // unchanged STAT: nothing to save
        {22, 5, 0x3, 0x11223344u, 0xaabbccddu, {}},
        {21, 2, 0, 0x100u, 7u, {}},                                // unchanged LIGH: nothing to save
    };
    CHECK(assemble_save_change_section(section, 0x100, records));

    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x05, 0x03, 0x00, 0x00, 0x00, 0x16, 0x1b, 0x0a,
                                             0x44, 0x33, 0x22, 0x11, 0x7c, 0xdd, 0xcc, 0xbb, 0xaa, 0x7c};
    CHECK(section.bytes == expected);
    CHECK_EQ(section.count, 1u);
    CHECK_EQ(get_location_field(section.location, 0x10), 0x114u);
    CHECK_EQ(get_location_field(section.location, 0x1c), 1u);
    CHECK_EQ(get_location_field(section.location, 0x00), 0x214u);
    CHECK_EQ(get_location_field(section.location, 0x04), 0x314u);
}

TEST_CASE(save_change_section_rejects_malformed_blocks_and_records)
{
    {
        SaveChangeSection section;  // no location block at all
        CHECK(!assemble_save_change_section(section, 0x100, {}));
        CHECK(section.error == "Save location block must be 110 bytes");
        CHECK(section.bytes.empty());
        CHECK_EQ(section.count, 0u);
    }
    {
        auto section = make_section(0x100, 0x100);
        set_location_field(section.location, 0x10, 0x0ff);
        CHECK(!assemble_save_change_section(section, 0x100, {}));
        CHECK(section.error == "Change-form section end precedes its start");
        CHECK_EQ(get_location_field(section.location, 0x0c), 0x100u);
    }
    {
        auto section = make_section(0x100, 0x100);
        const std::vector<SaveChangeRecord> records{{13, 0, 0x1, 0x8, 0, {}}};
        CHECK(!assemble_save_change_section(section, 0x100, records));
        CHECK(section.error == "Unsupported change-form record type: 13");
    }
    {
        auto section = make_section(0x100, 0x100);
        const std::vector<SaveChangeRecord> records{{0, 0, 0x20, 0, 0, {}, 1.0f}};
        CHECK(!assemble_save_change_section(section, 0x100, records));
        CHECK(section.error == "REFR change flags require an unported payload serializer");
        CHECK(section.bytes.empty());
        CHECK_EQ(get_location_field(section.location, 0x10), 0x100u);
    }
    {
        auto section = make_section(0x100, 0x100);
        const std::vector<SaveChangeRecord> records{{34, 0, 0x1, 0, 0, {}, 1.0f}};
        CHECK(!assemble_save_change_section(section, 0x100, records));
        CHECK(section.error == "FACT change record has no faction payload");
    }
    {
        auto section = make_section(0x100, 0x100);
        const std::vector<SaveChangeRecord> records{{22, 0, 0x6, 0x8, 0x42, {}}};
        CHECK(!assemble_save_change_section(section, 0x100, records));
        CHECK(section.error == "MISC change flags require an unported payload serializer");
        CHECK(section.bytes.empty());
        CHECK_EQ(get_location_field(section.location, 0x10), 0x100u);
    }
    {
        auto section = make_section(0x100, 0x100);
        const std::string longName(0x10000, 'a');
        const std::vector<SaveChangeRecord> records{{12, 0, 0x4, 0, 0, longName}};
        CHECK(!assemble_save_change_section(section, 0x100, records));
        CHECK(section.error == "ACTI full name exceeds 65535 bytes");
    }
}

TEST_CASE(save_change_section_validates_the_two_later_offsets)
{
    const std::vector<SaveChangeRecord> records{{23, 0, 0x1, 0x8, 0, {}}};
    {
        auto section = make_section(0x100, 0x100);
        set_location_field(section.location, 0x00, 0x0ff);
        CHECK(!assemble_save_change_section(section, 0x100, records));
        CHECK(section.error == "Location block field +0x00 precedes the change-form section end");
        CHECK_EQ(get_location_field(section.location, 0x0c), 0x100u);  // patched only on success
    }
    {
        auto section = make_section(0x100, 0x100);
        set_location_field(section.location, 0x04, 0x0ff);
        CHECK(!assemble_save_change_section(section, 0x100, records));
        CHECK(section.error == "Location block field +0x04 precedes the change-form section end");
    }
    {
        auto section = make_section(0xffffff00u, 0xffffff00u);
        set_location_field(section.location, 0x00, 0xffffffffu);
        set_location_field(section.location, 0x04, 0xffffffffu);
        CHECK(!assemble_save_change_section(section, 0xffffff00u, records));
        CHECK(section.error == "Shifted location block field +0x00 does not fit in 32 bits");
    }
    {
        auto section = make_section(0xfffffff8u, 0xfffffff8u);
        set_location_field(section.location, 0x00, 0xffffffffu);
        set_location_field(section.location, 0x04, 0xffffffffu);
        CHECK(!assemble_save_change_section(section, 0xfffffff8u, records));
        CHECK(section.error == "Change-form section exceeds 4 GiB");
    }
}
