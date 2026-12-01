#include "save_index.hpp"
#include "tes_faction.hpp"
#include "tes_object_refr.hpp"
#include "test_support.hpp"

TEST_CASE(saved_faction_reactions_round_trip_original_four_byte_count)
{
    SaveChangePayload change{};
    change.header.type = kFactionChangeType;
    change.header.changeFlags = 4;
    change.bytes = {6, 0, 0, 0, '|', 0, 0, 1, '|', 1, 0, 0, 0, '|', 2, 0, 0, 0, '|'};
    const auto decoded = decode_saved_faction_change(change);
    CHECK(decoded.error.empty());
    CHECK_EQ(decoded.reactionCountWidth, 4u);
    const auto encoded = reencode_saved_faction_reactions(*decoded.reactions, decoded.reactionCountWidth);
    CHECK(encoded && *encoded == change.bytes);
    CHECK(!reencode_saved_faction_reactions(*decoded.reactions, 3));
}

TEST_CASE(saved_form_batch_remaps_order_and_preserves_null_and_created_ids)
{
    SaveIndex save;
    save.plugins = {"base.esm", "addon.esm", "missing.esp"};
    const auto result = remap_save_forms(save, {"ADDON.ESM", "BASE.ESM"},
        {0, 0x00000801u, 0x01000456u, 0xff000002u, 0x00000801u});
    CHECK(result.error.empty());
    CHECK((result.formIds == std::vector<FormId>{0, 0x01000801u, 0x00000456u, 0xff000002u, 0x01000801u}));
    const auto missing = remap_save_forms(save, {"base.esm"}, {0x00000801u, 0x02000001u});
    CHECK(!missing.error.empty());
    CHECK(missing.formIds.empty());
}

TEST_CASE(saved_faction_change_decodes_flag_and_crime_fields)
{
    SaveChangePayload change{};
    change.header.type = kFactionChangeType;
    change.header.changeFlags = 0x80000007u;
    change.bytes = {0x21, 0, 0, 0x40, '|', 0, '|', 0x42, 0, 0, 0, '|',
                    7, 0, 0, 0, '|', 0xff, 0xff, 0xff, 0xff, '|'};
    const auto decoded = decode_saved_faction_change(change);
    CHECK(decoded.error.empty());
    CHECK_EQ(decoded.baseFlagBits.value(), 0x40000020u);
    CHECK(decoded.reactions->empty());
    CHECK_EQ(decoded.factionFlags.value(), 0x42u);
    CHECK_EQ(decoded.crimeCounts.value()[0], 7);
    CHECK_EQ(decoded.crimeCounts.value()[1], -1);
    CHECK_EQ(decoded.rawBaseFlags.value(), 0x40000021u);
    const auto encoded = reencode_saved_faction_change(decoded);
    CHECK(encoded && *encoded == change.bytes);
    change.bytes.back() = 0;
    CHECK(!decode_saved_faction_change(change).error.empty());
}

TEST_CASE(saved_faction_reactions_preserve_packed_ids_and_list_order)
{
    SaveChangePayload change{};
    change.header.changeFlags = 4;
    change.bytes = {8, '|', 0, 0, 1, '|', 0xfe, 0xff, 0xff, 0xff, '|', 3, 0, 0, 0, '|',
                       0x80, 0, 2, '|', 5, 0, 0, 0, '|', 0xff, 0xff, 0xff, 0xff, '|'};
    std::size_t cursor = 0;
    const auto decoded = read_saved_faction_reactions(change, cursor);
    CHECK(decoded.error.empty());
    CHECK(decoded.reactions.has_value());
    CHECK_EQ(decoded.reactions->size(), 2u);
    CHECK_EQ(cursor, change.bytes.size());
    CHECK(((*decoded.reactions)[0].target == PackedSaveRef{0x80, 0, 2}));
    CHECK_EQ((*decoded.reactions)[0].fightReaction, -1);
    CHECK_EQ((*decoded.reactions)[1].reaction, -2);

    change.bytes.pop_back();
    cursor = 0;
    CHECK(!read_saved_faction_reactions(change, cursor).error.empty());
    CHECK_EQ(cursor, 0u);
}

TEST_CASE(saved_element_counts_decode_all_three_widths)
{
    SaveChangePayload change{};
    change.bytes = {0xfc, '|', 0x01, 0x01, '|', 0x02, 0x00, 0x01, 0x00, '|', 0x03, 0x02};
    std::size_t cursor = 0;
    CHECK_EQ(read_saved_element_count(change, cursor).value(), 63u);
    CHECK_EQ(read_saved_element_count(change, cursor).value(), 64u);
    CHECK_EQ(read_saved_element_count(change, cursor).value(), 16384u);
    CHECK_EQ(cursor, 10u);
    CHECK(!read_saved_element_count(change, cursor));
    CHECK_EQ(cursor, 10u);
    ++cursor;
    CHECK(!read_saved_element_count(change, cursor));
    CHECK_EQ(cursor, 11u);
}

TEST_CASE(saved_base_form_flags_keep_unrelated_bits)
{
    SaveChangePayload change{};
    change.header.changeFlags = 1;
    change.bytes = {0xff, 0x00, 0x28, 0x00, 0x40, '|'};
    std::size_t cursor = 1;
    std::uint32_t flags = 0xffffffffu;
    CHECK(apply_saved_base_form_flags(change, cursor, false, flags));
    CHECK_EQ(flags, 0xfffffbdfu);
    CHECK_EQ(cursor, 6u);

    cursor = 1;
    flags = 0;
    CHECK(apply_saved_base_form_flags(change, cursor, true, flags));
    CHECK_EQ(flags, 0x00002800u);
    CHECK_EQ(cursor, 6u);

    cursor = 2;
    CHECK_EQ(apply_saved_base_form_flags(change, cursor, true, flags), false);
    CHECK_EQ(flags, 0x00002800u);
    CHECK_EQ(cursor, 2u);
    change.header.changeFlags = 0;
    CHECK(apply_saved_base_form_flags(change, cursor, true, flags));
    CHECK_EQ(cursor, 2u);
}

TEST_CASE(restored_faction_applies_to_only_the_matching_live_form)
{
    constexpr FormId id = 0x01001234u;
    RestoredFaction restored;
    restored.formId = id;
    restored.state.formFlags = 0x40002800u;
    restored.state.faction.factionFlags = 0x42u;
    restored.state.faction.reactions = {{0x02000008u, -1, 3}};
    restored.crimeCounts = std::array<std::int32_t, 2>{7, -1};

    TESFaction form;
    form.set_form_id(id);
    form.set_form_flags(0xffffffffu);
    CHECK(apply_restored_faction(form, restored));
    CHECK_EQ(form.form_flags(), 0xfffffbdfu);
    CHECK_EQ(form.flags(), 0x42u);
    CHECK_EQ(form.reactions().size(), 1u);
    CHECK_EQ(form.reactions()[0].target, 0x02000008u);
    CHECK_EQ(form.reactions()[0].reaction, -1);
    CHECK_EQ(form.reactions()[0].fightReaction, 3);
    CHECK_EQ(form.major_crime_count(), 7);
    CHECK_EQ(form.minor_crime_count(), -1);

    TESFaction wrong;
    wrong.set_form_id(id + 1);
    CHECK(!apply_restored_faction(wrong, restored));
    CHECK_EQ(wrong.flags(), 0u);
}

TEST_CASE(saved_reference_flags_and_scale_apply_only_to_the_matching_live_form)
{
    SaveChangePayload change{};
    change.header.type = kReferenceChangeType;
    change.header.changeFlags = 0x11;
    // TESForm flags and XSCL are serialized as little-endian dwords, each followed by '|'.
    change.bytes = {0x60, 0x28, 0x91, 0x00, '|', 0x00, 0x00, 0x20, 0x40, '|'}; // scale 2.5f
    const auto decoded = decode_saved_reference_change(change);
    CHECK(decoded.error.empty());
    CHECK(decoded.state.formFlags.has_value());
    CHECK_EQ(*decoded.state.formFlags, 0x00912860u);
    CHECK(decoded.state.scale.has_value());
    CHECK_EQ(*decoded.state.scale, 2.5f);

    constexpr FormId id = 0x0100abcd;
    RestoredReference restored{id, decoded.state, {}};
    TESObjectREFR form;
    form.set_form_id(id);
    form.set_form_flags(0xffffffffu);
    CHECK(apply_restored_reference(form, restored));
    CHECK_EQ(form.form_flags(), 0xffffffffu); // saved REFR mask was already present
    CHECK_EQ(form.scale(), 2.5f);

    TESObjectREFR wrong;
    wrong.set_form_id(id + 1);
    CHECK(!apply_restored_reference(wrong, restored));
    CHECK_EQ(wrong.scale(), 1.0f);

    RefrSaveState lowScale;
    lowScale.scale = 0.005f;
    form.apply_save_state(lowScale);
    CHECK_EQ(form.scale(), 0.01f);
    RefrSaveState highScale;
    highScale.scale = 10.5f;
    form.apply_save_state(highScale);
    CHECK_EQ(form.scale(), 10.0f);
}

TEST_CASE(saved_reference_decoder_rejects_unported_fields_and_bad_spacers)
{
    SaveChangePayload change{};
    change.header.type = kReferenceChangeType;
    change.header.changeFlags = 0x20;
    auto decoded = decode_saved_reference_change(change);
    CHECK(!decoded.error.empty());

    change.header.changeFlags = 0x10;
    change.bytes = {0, 0, 0, 0, 0};
    decoded = decode_saved_reference_change(change);
    CHECK(!decoded.error.empty());
}


#include <array>
#include <cstdint>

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

TEST_CASE(save_numeric_ids_match_reference_direct_and_mapped_paths)
{
    SaveNumericIdMap ids;
    const FormId missing = 0x02001234;
    const FormId live = 0x03005678;

    // The reference map registers null FormID zero at construction, so the first missing ID gets index one.
    CHECK_EQ(ids.add_form_id(0, false).value(), 0u);
    CHECK_EQ(ids.add_form_id(missing, false).value(), 1u);
    CHECK_EQ(ids.add_form_id(missing, false).value(), 1u);

    // Existing forms pass through unchanged and do not consume a map index.
    CHECK_EQ(ids.add_form_id(live, true).value(), live);
    CHECK_EQ(ids.add_form_id(0x0400789au, false).value(), 2u);

    CHECK_EQ(ids.get_form_id(1, false).value(), missing);
    CHECK_EQ(ids.get_form_id(live, true).value(), live);
    CHECK_EQ(ids.get_form_id(99, false).has_value(), false);

    ids.reset();
    CHECK_EQ(ids.add_form_id(missing, false).value(), 1u);
}
