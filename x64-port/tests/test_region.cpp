#include "form_factory.hpp"
#include "tes_region.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <new>
#include <string>
#include <utility>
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
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32(out, bits);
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

std::vector<std::uint8_t> u32(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

std::vector<std::uint8_t> point(float x, float y)
{
    std::vector<std::uint8_t> data;
    put_f32(data, x);
    put_f32(data, y);
    return data;
}

std::vector<std::uint8_t> points(std::initializer_list<std::pair<float, float>> values)
{
    std::vector<std::uint8_t> data;
    for (const auto& value : values)
    {
        put_f32(data, value.first);
        put_f32(data, value.second);
    }
    return data;
}

std::vector<std::uint8_t> colour(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t unused = 0)
{
    return {red, green, blue, unused};
}

std::vector<std::uint8_t> weather(std::uint32_t id, std::uint32_t chance, std::uint32_t chanceVar = 0)
{
    std::vector<std::uint8_t> data;
    put_u32(data, id);
    put_u32(data, chance);
    put_u32(data, chanceVar);
    return data;
}

std::vector<std::uint8_t> rdat(std::uint32_t type, std::uint8_t override, std::uint8_t priority)
{
    std::vector<std::uint8_t> data;
    put_u32(data, type);
    data.push_back(override);
    data.push_back(priority);
    data.push_back(0);
    data.push_back(0);
    return data;
}
} // namespace

TEST_CASE(decode_region_reads_the_area_runs_in_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MojaveRegion"));
    put_tag(payload, "RPLI", u32(0x40));
    put_tag(payload, "RPLD", points({{1.0f, 2.0f}, {3.0f, 4.0f}, {-5.0f, 6.0f}}));
    put_tag(payload, "RPLI", u32(0x80));
    put_tag(payload, "RPLD", points({{10.0f, 20.0f}, {30.0f, 40.0f}, {50.0f, 60.0f}, {70.0f, 80.0f}}));

    const auto fields = decode_region(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.areas.size(), 2u);

    CHECK_EQ(fields.areas[0].edgeFalloff, 0x40u);
    CHECK_EQ(fields.areas[0].points.size(), 3u);
    CHECK_EQ(fields.areas[0].payload.size(), 3u * RegionFields::kPointBytes);
    CHECK_EQ(fields.areas[0].points[0].x, 1.0f);
    CHECK_EQ(fields.areas[0].points[0].y, 2.0f);
    CHECK_EQ(fields.areas[0].points[1].x, 3.0f);
    CHECK_EQ(fields.areas[0].points[2].x, -5.0f);
    CHECK(fields.areas[0].bounds.present);
    CHECK_EQ(fields.areas[0].bounds.minX, -5.0f);
    CHECK_EQ(fields.areas[0].bounds.maxX, 3.0f);
    CHECK_EQ(fields.areas[0].bounds.minY, 2.0f);
    CHECK_EQ(fields.areas[0].bounds.maxY, 6.0f);

    CHECK_EQ(fields.areas[1].edgeFalloff, 0x80u);
    CHECK_EQ(fields.areas[1].points.size(), 4u);
    CHECK_EQ(fields.areas[1].payload.size(), 4u * RegionFields::kPointBytes);
    CHECK_EQ(fields.areas[1].points[3].x, 70.0f);
    CHECK_EQ(fields.areas[1].points[3].y, 80.0f);
    CHECK_EQ(fields.areas[1].bounds.minX, 10.0f);
    CHECK_EQ(fields.areas[1].bounds.maxX, 70.0f);
    CHECK_EQ(fields.areas[1].bounds.minY, 20.0f);
    CHECK_EQ(fields.areas[1].bounds.maxY, 80.0f);

    TESRegion region(fields);
    CHECK_EQ(region.form_type(), 55u);
    CHECK_EQ(region.editor_id(), std::string("MojaveRegion"));
    CHECK_EQ(region.area_count(), 2u);
    CHECK(region.area(0) != nullptr);
    CHECK_EQ(region.area(0)->points.size(), 3u);
    CHECK(region.area(2) == nullptr);

    // A single-point area is the one-point ring; the bbox is that point.
    std::vector<std::uint8_t> single;
    put_tag(single, "RPLI", u32(7));
    put_tag(single, "RPLD", point(9.0f, -11.0f));
    const auto singleFields = decode_region(single.data(), single.size());
    CHECK(singleFields.error.empty());
    CHECK_EQ(singleFields.areas.size(), 1u);
    CHECK_EQ(singleFields.areas[0].points.size(), 1u);
    CHECK_EQ(singleFields.areas[0].bounds.minX, 9.0f);
    CHECK_EQ(singleFields.areas[0].bounds.maxY, -11.0f);

    // RPLD before any RPLI has no open point list and is dropped, like Load's `if (loadState.pointList)`.
    std::vector<std::uint8_t> orphan;
    put_tag(orphan, "RPLD", point(1.0f, 1.0f));
    const auto orphanFields = decode_region(orphan.data(), orphan.size());
    CHECK(orphanFields.error.empty());
    CHECK_EQ(orphanFields.areas.size(), 0u);
}

TEST_CASE(decode_region_reads_the_map_colour)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "RCLR", colour(0x12, 0x34, 0x56, 0x78));

    const auto fields = decode_region(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.color.present);
    CHECK_EQ(fields.color.red, 0x12);
    CHECK_EQ(fields.color.green, 0x34);
    CHECK_EQ(fields.color.blue, 0x56);
    CHECK_EQ(fields.color.unused, 0x78);

    // A longer chunk is legal; only the first four bytes are the colour.
    std::vector<std::uint8_t> longer;
    put_tag(longer, "RCLR", {0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff});
    const auto longerFields = decode_region(longer.data(), longer.size());
    CHECK(longerFields.error.empty());
    CHECK_EQ(longerFields.color.red, 0xaa);
    CHECK_EQ(longerFields.color.green, 0xbb);
    CHECK_EQ(longerFields.color.blue, 0xcc);
    CHECK_EQ(longerFields.color.unused, 0xdd);
}

TEST_CASE(decode_region_defaults_match_the_constructor)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_region(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Defaults"));
    CHECK(!fields.color.present);
    CHECK_EQ(fields.color.red, 0);
    CHECK_EQ(fields.color.green, 0);
    CHECK_EQ(fields.color.blue, 0);
    CHECK_EQ(fields.worldspace, 0u);
    CHECK_EQ(fields.weatherChance, -1.0f);
    CHECK(!fields.bounds.present);
    CHECK(fields.areas.empty());
    CHECK(fields.dataEntries.empty());

    TESRegion region;
    CHECK_EQ(region.form_type(), 55u);
    CHECK(region.editor_id().empty());
    CHECK(!region.color().present);
    CHECK_EQ(region.worldspace(), 0u);
    CHECK_EQ(region.weather_chance(), -1.0f);
    CHECK(!region.bounds().present);
    CHECK_EQ(region.area_count(), 0u);
    CHECK_EQ(region.data_entry_count(), 0u);
    CHECK(region.primary_weather() == nullptr);
}

TEST_CASE(decode_region_rejects_short_area_headers_and_partial_points)
{
    std::vector<std::uint8_t> shortHeader;
    put_tag(shortHeader, "RPLI", {1, 2, 3});
    const auto headerFields = decode_region(shortHeader.data(), shortHeader.size());
    CHECK(!headerFields.error.empty());
    CHECK(headerFields.error.find("RPLI") != std::string::npos);

    std::vector<std::uint8_t> partial;
    put_tag(partial, "RPLI", u32(16));
    put_tag(partial, "RPLD", std::vector<std::uint8_t>(RegionFields::kPointBytes + 4, 0));
    const auto partialFields = decode_region(partial.data(), partial.size());
    CHECK(!partialFields.error.empty());
    CHECK(partialFields.error.find("RPLD") != std::string::npos);

    // An empty RPLD is a zero-point area, not malformed.
    std::vector<std::uint8_t> empty;
    put_tag(empty, "RPLI", u32(16));
    put_tag(empty, "RPLD", {});
    const auto emptyFields = decode_region(empty.data(), empty.size());
    CHECK(emptyFields.error.empty());
    CHECK_EQ(emptyFields.areas.size(), 1u);
    CHECK_EQ(emptyFields.areas[0].points.size(), 0u);
    CHECK(!emptyFields.areas[0].bounds.present);

    std::vector<std::uint8_t> shortWorld;
    put_tag(shortWorld, "WNAM", {1, 2, 3});
    CHECK(!decode_region(shortWorld.data(), shortWorld.size()).error.empty());

    std::vector<std::uint8_t> shortColour;
    put_tag(shortColour, "RCLR", {1, 2, 3});
    CHECK(!decode_region(shortColour.data(), shortColour.size()).error.empty());
}

TEST_CASE(decode_region_groups_data_entries_and_decodes_weather)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "RDAT", rdat(3, 1, 75));

    std::vector<std::uint8_t> weathers = weather(0x00000010, 25);
    const auto second = weather(0x00000020, 60, 0x00000030);
    weathers.insert(weathers.end(), second.begin(), second.end());
    put_tag(payload, "RDWT", weathers);
    put_tag(payload, "RDMP", text("Mojave Wasteland"));
    put_tag(payload, "ZZZZ", {0xde, 0xad});   // unknown, not part of the entry

    put_tag(payload, "RDAT", rdat(8, 0, 200));   // priority > 100 keeps the default 50
    put_tag(payload, "RDID", {1, 2, 3, 4});

    const auto fields = decode_region(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.dataEntries.size(), 2u);

    const RegionDataEntry& weatherEntry = fields.dataEntries[0];
    CHECK_EQ(weatherEntry.type, static_cast<std::uint32_t>(RegionDataType::weather));
    CHECK_EQ(weatherEntry.override, 1);
    CHECK_EQ(weatherEntry.priority, 75);
    CHECK_EQ(weatherEntry.weathers.size(), 2u);
    CHECK_EQ(weatherEntry.weathers[0].weather, 0x10u);
    CHECK_EQ(weatherEntry.weathers[0].chance, 25u);
    CHECK_EQ(weatherEntry.weathers[0].chanceVar, 0u);
    CHECK_EQ(weatherEntry.weathers[1].weather, 0x20u);
    CHECK_EQ(weatherEntry.weathers[1].chance, 60u);
    CHECK_EQ(weatherEntry.weathers[1].chanceVar, 0x30u);
    CHECK_EQ(weatherEntry.mapName, std::string("Mojave Wasteland"));
    CHECK_EQ(weatherEntry.subrecords.size(), 2u);   // RDWT and RDMP only
    CHECK_EQ(std::string(weatherEntry.subrecords[0].tag.data(), 4), std::string("RDWT"));
    CHECK_EQ(weatherEntry.subrecords[0].payload.size(), weathers.size());
    CHECK_EQ(std::string(weatherEntry.subrecords[1].tag.data(), 4), std::string("RDMP"));

    const RegionDataEntry& imposterEntry = fields.dataEntries[1];
    CHECK_EQ(imposterEntry.type, static_cast<std::uint32_t>(RegionDataType::imposter));
    CHECK_EQ(imposterEntry.override, 0);
    CHECK_EQ(imposterEntry.priority, RegionFields::kDefaultPriority);
    CHECK_EQ(imposterEntry.subrecords.size(), 1u);
    CHECK_EQ(std::string(imposterEntry.subrecords[0].tag.data(), 4), std::string("RDID"));
    CHECK_EQ(imposterEntry.subrecords[0].payload.size(), 4u);

    TESRegion region(fields);
    CHECK_EQ(region.data_entry_count(), 2u);
    CHECK(region.data_entry(0) != nullptr);
    CHECK(region.data_entry(2) == nullptr);
    CHECK(region.primary_weather() != nullptr);
    CHECK_EQ(region.primary_weather()->weather, 0x10u);

    // A partial RDWT is malformed, and a region-data subrecord with no RDAT has no owner.
    std::vector<std::uint8_t> partial;
    put_tag(partial, "RDAT", rdat(3, 0, 50));
    put_tag(partial, "RDWT", std::vector<std::uint8_t>(RegionFields::kWeatherEntryBytes - 1, 0));
    const auto partialFields = decode_region(partial.data(), partial.size());
    CHECK(!partialFields.error.empty());
    CHECK(partialFields.error.find("RDWT") != std::string::npos);

    std::vector<std::uint8_t> orphan;
    put_tag(orphan, "RDWT", weather(1, 2));
    const auto orphanFields = decode_region(orphan.data(), orphan.size());
    CHECK(orphanFields.error.empty());
    CHECK(orphanFields.dataEntries.empty());

    std::vector<std::uint8_t> shortData;
    put_tag(shortData, "RDAT", {1, 2, 3, 4, 5, 6, 7});
    CHECK(!decode_region(shortData.data(), shortData.size()).error.empty());
}

TEST_CASE(region_constructs_through_the_factory)
{
    register_region_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NevadaRegion"));
    put_tag(payload, "RCLR", colour(0x00, 0xff, 0x00));
    put_tag(payload, "WNAM", u32(0x00012345));
    put_tag(payload, "RPLI", u32(0x00000400));
    put_tag(payload, "RPLD", points({{-1.0f, -2.0f}, {3.0f, 4.0f}, {5.0f, 6.0f}}));
    put_tag(payload, "RDAT", rdat(3, 0, 50));
    put_tag(payload, "RDWT", weather(0x0000abcd, 70));
    put_tag(payload, "RDMP", text("Nevada"));
    put_tag(payload, "ZZZZ", {0x55, 0x66});   // unknown tag is skipped

    alignas(FormBase) unsigned char memory[4096] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(55, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 55u);

    auto* region = static_cast<TESRegion*>(form);
    CHECK_EQ(region->editor_id(), std::string("NevadaRegion"));
    CHECK(region->color().present);
    CHECK_EQ(region->color().green, 0xff);
    CHECK_EQ(region->worldspace(), 0x00012345u);
    CHECK_EQ(region->area_count(), 1u);
    CHECK_EQ(region->area(0)->edgeFalloff, 0x00000400u);
    CHECK_EQ(region->area(0)->points.size(), 3u);
    CHECK_EQ(region->area(0)->bounds.minX, -1.0f);
    CHECK_EQ(region->area(0)->bounds.maxX, 5.0f);
    CHECK_EQ(region->data_entry_count(), 1u);
    CHECK_EQ(region->data_entry(0)->weathers.size(), 1u);
    CHECK_EQ(region->data_entry(0)->weathers[0].weather, 0x0000abcdu);
    CHECK_EQ(region->data_entry(0)->mapName, std::string("Nevada"));
    CHECK(region->primary_weather() != nullptr);
    form->~FormBase();
}
