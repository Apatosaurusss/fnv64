#include "form_factory.hpp"
#include "tes_object_lvln.hpp"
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
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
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

// LVLO: level, two unused bytes, FormID, count, two unused bytes.
std::vector<std::uint8_t> lvlo(std::uint16_t level, std::uint32_t form, std::uint16_t count)
{
    std::vector<std::uint8_t> data;
    put_u16(data, level);
    put_u16(data, 0);
    put_u32(data, form);
    put_u16(data, count);
    put_u16(data, 0);
    return data;
}
} // namespace

TEST_CASE(decode_lvln_keeps_entry_order_and_fields)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RaiderMelee"));
    put_tag(payload, "LVLF", byte(0x05));
    put_tag(payload, "LVLD", byte(0x19));
    put_tag(payload, "LVLO", lvlo(5, 0x0001a2b3, 2));
    put_tag(payload, "LVLO", lvlo(10, 0x0001a2b4, 1));
    put_tag(payload, "LVLO", lvlo(1, 0x0001a2b5, 3));

    const auto fields = decode_lvln(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("RaiderMelee"));
    CHECK_EQ(fields.listFlags, 0x05);
    CHECK_EQ(fields.chanceNone, 0x19);
    CHECK_EQ(fields.entries.size(), 3u);

    CHECK_EQ(fields.entries[0].level, 5);
    CHECK_EQ(fields.entries[0].form, 0x0001a2b3u);
    CHECK_EQ(fields.entries[0].count, 2);
    CHECK_EQ(fields.entries[1].level, 10);
    CHECK_EQ(fields.entries[1].form, 0x0001a2b4u);
    CHECK_EQ(fields.entries[1].count, 1);
    CHECK_EQ(fields.entries[2].level, 1);
    CHECK_EQ(fields.entries[2].form, 0x0001a2b5u);
    CHECK_EQ(fields.entries[2].count, 3);
}

TEST_CASE(decode_lvln_defaults_and_skips_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));
    put_tag(payload, "ZZZZ", byte(0x7f));
    put_tag(payload, "LVLG", std::vector<std::uint8_t>{0x10, 0x20, 0x30, 0x40});

    const auto fields = decode_lvln(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Empty"));
    CHECK_EQ(fields.listFlags, 0u);
    CHECK_EQ(fields.chanceNone, 0u);
    CHECK(fields.entries.empty());
}

TEST_CASE(decode_lvln_rejects_a_short_entry)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Short"));
    put_tag(payload, "LVLO", std::vector<std::uint8_t>{5, 0, 0, 0, 1, 2, 3, 4, 2, 0, 0});

    const auto fields = decode_lvln(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.entries.empty());
}

TEST_CASE(lvln_constructs_through_the_factory)
{
    register_lvln_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RaiderRanged"));
    put_tag(payload, "LVLF", byte(0x01));
    put_tag(payload, "LVLD", byte(0x0a));
    put_tag(payload, "LVLO", lvlo(2, 0x0001a2b6, 4));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(45, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 45u);

    auto* lvln = static_cast<TESLevCharacter*>(form);
    CHECK_EQ(lvln->editor_id(), std::string("RaiderRanged"));
    CHECK_EQ(lvln->list_flags(), 1u);
    CHECK_EQ(lvln->chance_none(), 0x0a);
    CHECK_EQ(lvln->entries().size(), 1u);
    CHECK_EQ(lvln->entries()[0].level, 2);
    CHECK_EQ(lvln->entries()[0].form, 0x0001a2b6u);
    CHECK_EQ(lvln->entries()[0].count, 4);
    form->~FormBase();
}
