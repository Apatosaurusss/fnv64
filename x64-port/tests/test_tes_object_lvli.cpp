#include "form_factory.hpp"
#include "tes_object_lvli.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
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

TEST_CASE(decode_lvli_reads_entries_in_file_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyLeveledItem"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0x44));
    put_tag(payload, "LVLD", std::vector<std::uint8_t>{25});
    put_tag(payload, "LVLF", std::vector<std::uint8_t>{0x05});
    put_tag(payload, "LVLO", lvlo(1, 0x00000100u, 1));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));   // no case in TESLevItem::LoadForm
    put_tag(payload, "LVLG", std::vector<std::uint8_t>{0x78, 0x56, 0x34, 0x12});   // dropped
    put_tag(payload, "LVLO", lvlo(7, 0x00000200u, 3));
    put_tag(payload, "COED", std::vector<std::uint8_t>(12, 0x22));   // dropped
    put_tag(payload, "LVLO", lvlo(65535, 0x00000300u, 65535));

    const auto fields = decode_lvli(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyLeveledItem"));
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

TEST_CASE(decode_lvli_defaults_when_state_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyList"));

    const auto fields = decode_lvli(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EmptyList"));
    CHECK_EQ(fields.chanceNone, 0u);
    CHECK_EQ(fields.flags, 0u);
    CHECK(fields.entries.empty());

    // The default object is type 52 with the TESLeveledList::InitializeComponent state.
    TESLevItem form;
    CHECK_EQ(form.form_type(), 52u);
    CHECK(form.editor_id().empty());
    CHECK_EQ(form.chance_none(), 0u);
    CHECK_EQ(form.flags(), 0u);
    CHECK(form.entries().empty());
}

TEST_CASE(decode_lvli_rejects_a_short_lvlo)
{
    for (const auto& data : {std::vector<std::uint8_t>{}, std::vector<std::uint8_t>(11, 0x11),
                             std::vector<std::uint8_t>(4, 0x22)})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "LVLO", data);

        const auto fields = decode_lvli(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("LVLO") != std::string::npos);
    }
}

TEST_CASE(decode_lvli_rejects_short_state_bytes)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "LVLD", std::vector<std::uint8_t>{});

        const auto fields = decode_lvli(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("LVLD") != std::string::npos);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "LVLF", std::vector<std::uint8_t>{});

        const auto fields = decode_lvli(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("LVLF") != std::string::npos);
    }
}

TEST_CASE(lvli_constructs_through_the_factory)
{
    register_lvli_form();
    register_lvli_form();   // a second registration is refused by the factory, not a crash

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryLeveledItem"));
    put_tag(payload, "LVLD", std::vector<std::uint8_t>{10});
    put_tag(payload, "LVLF", std::vector<std::uint8_t>{0x02});
    put_tag(payload, "LVLO", lvlo(2, 0x0000abcdu, 4));
    put_tag(payload, "LVLO", lvlo(9, 0x0000abceu, 1));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(52, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 52u);

    auto* lvli = static_cast<TESLevItem*>(form);
    CHECK_EQ(lvli->editor_id(), std::string("FactoryLeveledItem"));
    CHECK_EQ(lvli->chance_none(), 10u);
    CHECK_EQ(lvli->flags(), 0x02u);
    CHECK_EQ(lvli->entries().size(), 2u);
    CHECK_EQ(lvli->entries()[0].level, 2u);
    CHECK_EQ(lvli->entries()[0].formId, 0x0000abcdu);
    CHECK_EQ(lvli->entries()[0].count, 4u);
    CHECK_EQ(lvli->entries()[1].level, 9u);
    CHECK_EQ(lvli->entries()[1].formId, 0x0000abceu);
    CHECK_EQ(lvli->entries()[1].count, 1u);
    form->~FormBase();
}

TEST_CASE(lvli_factory_refuses_a_malformed_record)
{
    register_lvli_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "LVLO", std::vector<std::uint8_t>(8, 0x11));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(52, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(std::string(error).find("rejected") != std::string::npos);
}
