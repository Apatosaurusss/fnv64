#include "form_factory.hpp"
#include "tes_object_eczn.hpp"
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
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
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

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

std::vector<std::uint8_t> eczn_data(std::uint32_t owner, int rank, int minimum, int maximum, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    put_u32(data, owner);
    data.push_back(static_cast<std::uint8_t>(rank));
    data.push_back(static_cast<std::uint8_t>(minimum));
    data.push_back(static_cast<std::uint8_t>(maximum));
    data.push_back(flags);
    return data;
}
} // namespace

TEST_CASE(decode_eczn_reads_edid_obnd_and_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("HooverDamZone"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "DATA", eczn_data(0x12345678u, 2, 5, 12, 3));

    const auto fields = decode_eczn(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("HooverDamZone"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.max[2], 30);
    CHECK_EQ(fields.owner, 0x12345678u);
    CHECK_EQ(fields.rank, 2);
    CHECK_EQ(fields.minimumLevel, 5);
    CHECK_EQ(fields.maximumLevel, 12);
    CHECK_EQ(fields.flags, 3u);
}

TEST_CASE(decode_eczn_reads_signed_rank_and_levels)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", eczn_data(0, -1, -5, 127, 0));

    const auto fields = decode_eczn(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.rank, -1);
    CHECK_EQ(fields.minimumLevel, -5);
    CHECK_EQ(fields.maximumLevel, 127);
    CHECK(fields.bounds.present == false);
}

TEST_CASE(decode_eczn_defaults_to_the_zeroed_data_block)
{
    std::vector<std::uint8_t> onlyId;
    put_tag(onlyId, "EDID", text("NoDataZone"));
    const auto fields = decode_eczn(onlyId.data(), onlyId.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.owner, 0u);
    CHECK_EQ(fields.rank, 0);
    CHECK_EQ(fields.minimumLevel, 0);
    CHECK_EQ(fields.maximumLevel, 0);
    CHECK_EQ(fields.flags, 0u);
    CHECK(!fields.bounds.present);

    const auto empty = decode_eczn(nullptr, 0);
    CHECK(empty.error.empty());
    CHECK_EQ(empty.owner, 0u);

    BGSEncounterZone zone;
    CHECK_EQ(zone.form_type(), 97u);
    CHECK_EQ(zone.owner(), 0u);
    CHECK_EQ(zone.rank(), 0);
    CHECK_EQ(zone.minimum_level(), 0);
    CHECK_EQ(zone.maximum_level(), 0);
    CHECK_EQ(zone.flags(), 0u);
    CHECK(!zone.never_resets());
    CHECK(!zone.match_pc_below_minimum());
    CHECK(!zone.bounds().present);
}

TEST_CASE(decode_eczn_rejects_short_fixed_size_chunks)
{
    std::vector<std::uint8_t> shortData;
    put_tag(shortData, "DATA", std::vector<std::uint8_t>(7, 0));
    auto fields = decode_eczn(shortData.data(), shortData.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);

    std::vector<std::uint8_t> emptyData;
    put_tag(emptyData, "DATA", {});
    fields = decode_eczn(emptyData.data(), emptyData.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);

    std::vector<std::uint8_t> shortObnd;
    put_tag(shortObnd, "OBND", std::vector<std::uint8_t>(11, 0));
    fields = decode_eczn(shortObnd.data(), shortObnd.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);
}

TEST_CASE(decode_eczn_ignores_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "DATA", eczn_data(0x2au, 0, 8, 0, 1));
    put_tag(payload, "YYYY", std::vector<std::uint8_t>(3, 0xbb));

    const auto fields = decode_eczn(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.owner, 0x2au);
    CHECK_EQ(fields.minimumLevel, 8);
    CHECK_EQ(fields.maximumLevel, 0);
    CHECK_EQ(fields.flags, 1u);
}

TEST_CASE(decode_eczn_reports_a_truncated_subrecord)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("X"));
    payload.push_back('D');
    payload.push_back('A');
    // Only two bytes of the next tag: the walk must report it rather than read past the end.
    const auto fields = decode_eczn(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(eczn_constructs_through_the_factory)
{
    register_eczn_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("BisonSteve"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "DATA", eczn_data(0x000abcdeu, 3, 2, 20, 2));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(97, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 97u);

    auto* zone = static_cast<BGSEncounterZone*>(form);
    CHECK_EQ(zone->editor_id(), std::string("BisonSteve"));
    CHECK_EQ(zone->owner(), 0x000abcdeu);
    CHECK_EQ(zone->rank(), 3);
    CHECK_EQ(zone->minimum_level(), 2);
    CHECK_EQ(zone->maximum_level(), 20);
    CHECK_EQ(zone->flags(), 2u);
    CHECK(!zone->never_resets());
    CHECK(zone->match_pc_below_minimum());
    CHECK(zone->bounds().present);
    CHECK_EQ(zone->bounds().max[2], 6);
    form->~FormBase();
}

TEST_CASE(eczn_factory_refuses_a_short_data_chunk)
{
    register_eczn_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{1, 0, 0, 0});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(97, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
