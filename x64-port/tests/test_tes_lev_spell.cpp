#include "form_factory.hpp"
#include "tes_lev_spell.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

std::vector<std::uint8_t> byte(std::uint8_t value)
{
    return std::vector<std::uint8_t>{value};
}

// LVLO is 12 bytes: level at +0x00, a skipped word at +0x02, FormID at +0x04, count at +0x08 and another skipped
// word at +0x0a. The padding is deliberately non-zero so a decoder that packs the fields together fails this test.
std::vector<std::uint8_t> lvlo(std::uint16_t level, std::uint32_t formId, std::uint16_t count)
{
    std::vector<std::uint8_t> data;
    put_u16(data, level);
    put_u16(data, 0xaaaa);
    put_u32(data, formId);
    put_u16(data, count);
    put_u16(data, 0xbbbb);
    return data;
}
} // namespace

TEST_CASE(decode_lvsp_reads_entries_in_file_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyLeveledSpell"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0x44));   // dropped
    put_tag(payload, "LVLD", byte(25));
    put_tag(payload, "LVLF", byte(0x05));
    put_tag(payload, "LVLO", lvlo(1, 0x00000100u, 1));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));   // no case in TESLevSpell::LoadForm
    put_tag(payload, "LVLG", std::vector<std::uint8_t>{0x78, 0x56, 0x34, 0x12});   // dropped
    put_tag(payload, "LVLO", lvlo(7, 0x00000200u, 3));
    put_tag(payload, "COED", std::vector<std::uint8_t>(12, 0x22));   // dropped
    put_tag(payload, "LVLO", lvlo(65535, 0x00000300u, 65535));

    const auto fields = decode_lvsp(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyLeveledSpell"));
    CHECK_EQ(fields.chanceNone, 25u);
    CHECK_EQ(fields.flags, 0x05u);
    CHECK_EQ(fields.entries.size(), 3u);
    CHECK_EQ(fields.entries[0].level, 1u);
    CHECK_EQ(fields.entries[0].formId, 0x00000100u);
    CHECK_EQ(fields.entries[0].count, 1u);
    CHECK_EQ(fields.entries[1].level, 7u);
    CHECK_EQ(fields.entries[1].formId, 0x00000200u);
    CHECK_EQ(fields.entries[1].count, 3u);
    CHECK_EQ(fields.entries[2].level, 65535u);
    CHECK_EQ(fields.entries[2].formId, 0x00000300u);
    CHECK_EQ(fields.entries[2].count, 65535u);
}

TEST_CASE(decode_lvsp_defaults_when_state_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyList"));

    const auto fields = decode_lvsp(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EmptyList"));
    CHECK_EQ(fields.chanceNone, 0u);
    CHECK_EQ(fields.flags, 0u);
    CHECK(fields.entries.empty());

    // The default object is type 76 with the TESLeveledList::InitializeComponent state.
    TESLevSpell form;
    CHECK_EQ(form.form_type(), 76u);
    CHECK(form.editor_id().empty());
    CHECK_EQ(form.chance_none(), 0u);
    CHECK_EQ(form.flags(), 0u);
    CHECK(form.entries().empty());
}

TEST_CASE(decode_lvsp_zero_fills_a_short_lvlo)
{
    // Eight bytes supply the level and the FormID but no count; the reference's memset leaves count at zero.
    std::vector<std::uint8_t> shortEntry;
    put_u16(shortEntry, 3);
    put_u16(shortEntry, 0xaaaa);
    put_u32(shortEntry, 0x0000beefu);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "LVLO", shortEntry);
    put_tag(payload, "LVLO", std::vector<std::uint8_t>{});   // nothing at all: an all-zero entry

    // An oversized chunk is read as 12 bytes; the trailing word is ignored.
    auto overlong = lvlo(9, 0x0000cafeu, 4);
    overlong.push_back(0xcc);
    overlong.push_back(0xdd);
    overlong.push_back(0xee);
    overlong.push_back(0xff);
    put_tag(payload, "LVLO", overlong);

    const auto fields = decode_lvsp(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.entries.size(), 3u);

    CHECK_EQ(fields.entries[0].level, 3u);
    CHECK_EQ(fields.entries[0].formId, 0x0000beefu);
    CHECK_EQ(fields.entries[0].count, 0u);

    CHECK_EQ(fields.entries[1].level, 0u);
    CHECK_EQ(fields.entries[1].formId, 0u);
    CHECK_EQ(fields.entries[1].count, 0u);

    CHECK_EQ(fields.entries[2].level, 9u);
    CHECK_EQ(fields.entries[2].formId, 0x0000cafeu);
    CHECK_EQ(fields.entries[2].count, 4u);
}

TEST_CASE(decode_lvsp_rejects_broken_framing)
{
    // The subrecord header claims 16 bytes but the payload ends after 4, so the shared walk rejects the record.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Broken"));
    payload.insert(payload.end(), {'L', 'V', 'L', 'O'});
    put_u16(payload, 16);
    payload.insert(payload.end(), {1, 2, 3, 4});

    const auto fields = decode_lvsp(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(lvsp_constructs_through_the_factory)
{
    register_lvsp_form();
    register_lvsp_form();   // a second registration is refused by the factory, not a crash

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryLeveledSpell"));
    put_tag(payload, "LVLD", byte(10));
    put_tag(payload, "LVLF", byte(0x02));
    put_tag(payload, "LVLO", lvlo(2, 0x0000abcdu, 4));
    put_tag(payload, "LVLO", lvlo(9, 0x0000abceu, 1));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(76, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 76u);

    auto* lvsp = static_cast<TESLevSpell*>(form);
    CHECK_EQ(lvsp->editor_id(), std::string("FactoryLeveledSpell"));
    CHECK_EQ(lvsp->chance_none(), 10u);
    CHECK_EQ(lvsp->flags(), 0x02u);
    CHECK_EQ(lvsp->entries().size(), 2u);
    CHECK_EQ(lvsp->entries()[0].level, 2u);
    CHECK_EQ(lvsp->entries()[0].formId, 0x0000abcdu);
    CHECK_EQ(lvsp->entries()[0].count, 4u);
    CHECK_EQ(lvsp->entries()[1].level, 9u);
    CHECK_EQ(lvsp->entries()[1].formId, 0x0000abceu);
    CHECK_EQ(lvsp->entries()[1].count, 1u);
    form->~FormBase();
}

TEST_CASE(lvsp_factory_refuses_a_malformed_record)
{
    register_lvsp_form();

    std::vector<std::uint8_t> payload;
    payload.insert(payload.end(), {'L', 'V', 'L', 'O'});
    put_u16(payload, 12);
    payload.insert(payload.end(), {1, 2, 3, 4});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(76, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(std::string(error).find("rejected") != std::string::npos);
}
