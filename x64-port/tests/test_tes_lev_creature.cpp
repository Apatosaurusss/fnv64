#include "form_factory.hpp"
#include "tes_lev_creature.hpp"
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

// OBND: min xyz, max xyz, each int16.
std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    put_u16(data, static_cast<std::uint16_t>(minX));
    put_u16(data, static_cast<std::uint16_t>(minY));
    put_u16(data, static_cast<std::uint16_t>(minZ));
    put_u16(data, static_cast<std::uint16_t>(maxX));
    put_u16(data, static_cast<std::uint16_t>(maxY));
    put_u16(data, static_cast<std::uint16_t>(maxZ));
    return data;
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

// COED: ContainerItemExtra (FormID, rank/global word, float health).
std::vector<std::uint8_t> coed(std::uint32_t form, std::uint32_t rankOrGlobal, float health)
{
    std::vector<std::uint8_t> data;
    put_u32(data, form);
    put_u32(data, rankOrGlobal);
    std::uint32_t bits = 0;
    std::memcpy(&bits, &health, sizeof(bits));
    put_u32(data, bits);
    return data;
}
} // namespace

TEST_CASE(decode_lvlc_keeps_entry_order_and_fields)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RaiderMeleeList"));
    put_tag(payload, "OBND", obnd(-8, -4, 0, 8, 4, 64));
    put_tag(payload, "LVLF", byte(0x05));
    put_tag(payload, "LVLD", byte(0x19));
    put_tag(payload, "LVLG", std::vector<std::uint8_t>{0x10, 0x20, 0x30, 0x40});
    put_tag(payload, "LVLO", lvlo(5, 0x0001a2b3, 2));
    put_tag(payload, "COED", coed(0x0001a2b3, 3, 0.5f));
    put_tag(payload, "LVLO", lvlo(10, 0x0001a2b4, 1));
    put_tag(payload, "LVLO", lvlo(1, 0x0001a2b5, 3));
    put_tag(payload, "MODL", text("creatures\\raider.nif"));
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0x01, 0x02, 0x03});

    const auto fields = decode_lvlc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("RaiderMeleeList"));
    CHECK_EQ(fields.model, std::string("creatures\\raider.nif"));
    CHECK_EQ(fields.listFlags, 0x05);
    CHECK_EQ(fields.chanceNone, 0x19);
    CHECK_EQ(fields.chanceGlobal, 0x40302010u);

    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -8);
    CHECK_EQ(fields.bounds.min[1], -4);
    CHECK_EQ(fields.bounds.min[2], 0);
    CHECK_EQ(fields.bounds.max[0], 8);
    CHECK_EQ(fields.bounds.max[1], 4);
    CHECK_EQ(fields.bounds.max[2], 64);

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

    // COED belongs to the LVLO it followed, not to the last entry in the record.
    CHECK(fields.entries[0].hasExtra);
    CHECK_EQ(fields.entries[0].extra.form, 0x0001a2b3u);
    CHECK_EQ(fields.entries[0].extra.rankOrGlobal, 3u);
    CHECK(fields.entries[0].extra.health == 0.5f);
    CHECK(!fields.entries[1].hasExtra);
    CHECK(!fields.entries[2].hasExtra);
}

TEST_CASE(decode_lvlc_defaults_and_skips_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));
    put_tag(payload, "ZZZZ", byte(0x7f));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x22));
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0x01, 0x02});

    const auto fields = decode_lvlc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Empty"));
    CHECK(fields.model.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.listFlags, 0u);
    CHECK_EQ(fields.chanceNone, 0u);
    CHECK_EQ(fields.chanceGlobal, 0u);
    CHECK(fields.entries.empty());
}

TEST_CASE(decode_lvlc_zero_fills_short_fixed_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Short"));
    put_tag(payload, "LVLD", std::vector<std::uint8_t>{});
    put_tag(payload, "LVLF", std::vector<std::uint8_t>{});
    // Four of OBND's twelve bytes: the rest of the box stays zero.
    put_tag(payload, "OBND", std::vector<std::uint8_t>{0x0a, 0x00, 0xec, 0xff});
    // Six of LVLO's twelve bytes: level 5, pad, and the low half of the FormID.
    put_tag(payload, "LVLO", std::vector<std::uint8_t>{0x05, 0x00, 0x00, 0x00, 0x11, 0x22});
    // Four of COED's twelve bytes: the FormID only.
    put_tag(payload, "COED", std::vector<std::uint8_t>{0x4d, 0x3c, 0x2b, 0x1a});
    put_tag(payload, "LVLG", std::vector<std::uint8_t>{});

    const auto fields = decode_lvlc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.listFlags, 0u);
    CHECK_EQ(fields.chanceNone, 0u);
    CHECK_EQ(fields.chanceGlobal, 0u);

    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], 10);
    CHECK_EQ(fields.bounds.min[1], -20);
    CHECK_EQ(fields.bounds.min[2], 0);
    CHECK_EQ(fields.bounds.max[0], 0);

    CHECK_EQ(fields.entries.size(), 1u);
    CHECK_EQ(fields.entries[0].level, 5);
    CHECK_EQ(fields.entries[0].form, 0x00002211u);
    CHECK_EQ(fields.entries[0].count, 0u);
    CHECK(fields.entries[0].hasExtra);
    CHECK_EQ(fields.entries[0].extra.form, 0x1a2b3c4du);
    CHECK_EQ(fields.entries[0].extra.rankOrGlobal, 0u);
    CHECK(fields.entries[0].extra.health == 0.0f);
}

TEST_CASE(decode_lvlc_rejects_broken_framing)
{
    // The LVLO header declares 12 bytes but the payload ends after three.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Broken"));
    const char tag[4] = {'L', 'V', 'L', 'O'};
    payload.insert(payload.end(), tag, tag + 4);
    put_u16(payload, 12);
    payload.push_back(0x05);
    payload.push_back(0x00);
    payload.push_back(0x00);

    const auto fields = decode_lvlc(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.entries.empty());
}

TEST_CASE(lvlc_constructs_through_the_factory)
{
    register_lvlc_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RaiderRangedList"));
    put_tag(payload, "LVLF", byte(0x01));
    put_tag(payload, "LVLD", byte(0x0a));
    put_tag(payload, "LVLG", std::vector<std::uint8_t>{0x01, 0x00, 0x00, 0x00});
    put_tag(payload, "LVLO", lvlo(2, 0x0001a2b6, 4));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(44, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 44u);

    auto* lvlc = static_cast<TESLevCreature*>(form);
    CHECK_EQ(lvlc->editor_id(), std::string("RaiderRangedList"));
    CHECK_EQ(lvlc->list_flags(), 1u);
    CHECK_EQ(lvlc->chance_none(), 0x0a);
    CHECK_EQ(lvlc->chance_global(), 1u);
    CHECK_EQ(lvlc->entries().size(), 1u);
    CHECK_EQ(lvlc->entries()[0].level, 2);
    CHECK_EQ(lvlc->entries()[0].form, 0x0001a2b6u);
    CHECK_EQ(lvlc->entries()[0].count, 4);
    form->~FormBase();
}
