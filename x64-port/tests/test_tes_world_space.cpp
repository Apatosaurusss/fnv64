#include "form_factory.hpp"
#include "tes_world_space.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <limits>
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

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value));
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

std::vector<std::uint8_t> bytes(std::initializer_list<std::uint8_t> values)
{
    return std::vector<std::uint8_t>(values);
}

std::vector<std::uint8_t> u32le(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

std::vector<std::uint8_t> mnam(std::int32_t useableX, std::int32_t useableY, std::int16_t nwX,
                               std::int16_t nwY, std::int16_t seX, std::int16_t seY)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(useableX));
    put_u32(data, static_cast<std::uint32_t>(useableY));
    put_u16(data, static_cast<std::uint16_t>(nwX));
    put_u16(data, static_cast<std::uint16_t>(nwY));
    put_u16(data, static_cast<std::uint16_t>(seX));
    put_u16(data, static_cast<std::uint16_t>(seY));
    return data;
}

std::vector<std::uint8_t> onam(float scale, float x, float y)
{
    std::vector<std::uint8_t> data;
    put_f32(data, scale);
    put_f32(data, x);
    put_f32(data, y);
    return data;
}

std::vector<std::uint8_t> point(float x, float y)
{
    std::vector<std::uint8_t> data;
    put_f32(data, x);
    put_f32(data, y);
    return data;
}

std::vector<std::uint8_t> dnam(float land, float water)
{
    std::vector<std::uint8_t> data;
    put_f32(data, land);
    put_f32(data, water);
    return data;
}
} // namespace

TEST_CASE(decode_world_space_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("WastelandNV"));
    put_tag(payload, "FULL", text("Mojave Wasteland"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0)); // skipped: TESBoundObject state
    put_tag(payload, "DATA", bytes({0x01}));
    put_tag(payload, "CNAM", u32le(0x000abcde));
    put_tag(payload, "INAM", u32le(0x000abcdf));
    put_tag(payload, "NAM2", u32le(0x000abce0));
    put_tag(payload, "NAM3", u32le(0x000abce1));
    put_tag(payload, "NAM4", point(100.5f, 0.0f));
    put_tag(payload, "WNAM", u32le(0x000abc01));
    put_tag(payload, "PNAM", bytes({0x0d, 0x00}));
    put_tag(payload, "DNAM", dnam(-3000.0f, 10500.0f));
    put_tag(payload, "MNAM", mnam(32, 24, -3, -2, 5, 6));
    put_tag(payload, "ONAM", onam(1.5f, 2.25f, -3.5f));
    put_tag(payload, "NAM0", point(-8192.0f, -4096.0f));
    put_tag(payload, "NAM9", point(8192.0f, 4096.0f));
    put_tag(payload, "XEZN", u32le(0x000abc02));
    put_tag(payload, "ZNAM", u32le(0x000abc03));
    put_tag(payload, "NNAM", text("textures\\canopy.dds"));
    put_tag(payload, "XNAM", text("textures\\waternoise.dds"));
    put_tag(payload, "NAMS", u32le(0)); // skipped: associated actor value
    put_tag(payload, "ICON", text("interface\\icons\\map.dds")); // skipped: TESTexture

    const auto fields = decode_world_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("WastelandNV"));
    CHECK_EQ(fields.fullName, std::string("Mojave Wasteland"));
    CHECK_EQ(fields.flags, 0x01u);
    CHECK_EQ(fields.climate, 0x000abcdeu);
    CHECK_EQ(fields.imageSpace, 0x000abcdfu);
    CHECK_EQ(fields.worldWater, 0x000abce0u);
    CHECK_EQ(fields.lodWater, 0x000abce1u);
    CHECK_EQ(fields.lodWaterHeight, 100.5f);
    CHECK_EQ(fields.parentWorld, 0x000abc01u);
    CHECK_EQ(fields.parentUseFlags, 0x000du);
    CHECK_EQ(fields.defaultLandHeight, -3000.0f);
    CHECK_EQ(fields.defaultWaterHeight, 10500.0f);
    CHECK_EQ(fields.mapData.useableX, 32);
    CHECK_EQ(fields.mapData.useableY, 24);
    CHECK_EQ(fields.mapData.northWest.x, -3);
    CHECK_EQ(fields.mapData.northWest.y, -2);
    CHECK_EQ(fields.mapData.southEast.x, 5);
    CHECK_EQ(fields.mapData.southEast.y, 6);
    CHECK_EQ(fields.mapOffset.scale, 1.5f);
    CHECK_EQ(fields.mapOffset.x, 2.25f);
    CHECK_EQ(fields.mapOffset.y, -3.5f);
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.minX, -8192.0f);
    CHECK_EQ(fields.bounds.minY, -4096.0f);
    CHECK_EQ(fields.bounds.maxX, 8192.0f);
    CHECK_EQ(fields.bounds.maxY, 4096.0f);
    CHECK_EQ(fields.encounterZone, 0x000abc02u);
    CHECK_EQ(fields.music, 0x000abc03u);
    CHECK_EQ(fields.canopyTexture, std::string("textures\\canopy.dds"));
    CHECK_EQ(fields.waterNoiseTexture, std::string("textures\\waternoise.dds"));
}

TEST_CASE(decode_world_space_reduces_duplicate_bound_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "NAM0", point(100.0f, 100.0f));
    put_tag(payload, "NAM0", point(-50.0f, 20.0f));
    put_tag(payload, "NAM9", point(200.0f, 200.0f));
    put_tag(payload, "NAM9", point(150.0f, 300.0f));

    const auto fields = decode_world_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.bounds.present);
    // NAM0 can only lower the minimum; NAM9 can only raise the maximum.
    CHECK_EQ(fields.bounds.minX, -50.0f);
    CHECK_EQ(fields.bounds.minY, 20.0f);
    CHECK_EQ(fields.bounds.maxX, 200.0f);
    CHECK_EQ(fields.bounds.maxY, 300.0f);
}

TEST_CASE(decode_world_space_keeps_the_constructor_defaults)
{
    const std::uint8_t empty = 0;
    const auto fields = decode_world_space(&empty, 0);
    CHECK(fields.error.empty());
    // InitializeData clears cFlags and then sets bit 0 for a normal (non-reserved) form.
    CHECK_EQ(fields.flags, 0x01u);
    CHECK_EQ(fields.parentUseFlags, 0x00u);
    CHECK_EQ(fields.lodWaterHeight, 0.0f);
    // The reference's land-height constant is the -2048 terrain sea-level default; water starts at 0.
    CHECK_EQ(fields.defaultLandHeight, -2048.0f);
    CHECK_EQ(fields.defaultWaterHeight, 0.0f);
    CHECK_EQ(fields.mapOffset.scale, 1.0f);
    CHECK_EQ(fields.mapOffset.x, 0.0f);
    CHECK_EQ(fields.mapOffset.y, 0.0f);
    CHECK_EQ(fields.mapData.useableX, 0);
    CHECK_EQ(fields.mapData.southEast.y, 0);
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.bounds.minX, std::numeric_limits<float>::max());
    CHECK_EQ(fields.bounds.maxX, -std::numeric_limits<float>::max());
    CHECK(fields.editorId.empty());
    CHECK(fields.fullName.empty());

    const TESWorldSpace world;
    CHECK_EQ(world.form_type(), 65u);
    CHECK_EQ(world.flags(), 0x01u);
    CHECK(world.small_world());
    CHECK_EQ(world.default_land_height(), -2048.0f);
    CHECK_EQ(world.map_offset().scale, 1.0f);
    CHECK_EQ(world.parent_use_flags(), 0x00u);
}

TEST_CASE(decode_world_space_rejects_short_fixed_size_chunks)
{
    std::vector<std::uint8_t> emptyData;
    put_tag(emptyData, "DATA", {});
    CHECK(!decode_world_space(emptyData.data(), emptyData.size()).error.empty());

    std::vector<std::uint8_t> shortDnam;
    put_tag(shortDnam, "DNAM", std::vector<std::uint8_t>(4, 0));
    CHECK(!decode_world_space(shortDnam.data(), shortDnam.size()).error.empty());

    std::vector<std::uint8_t> shortMnam;
    put_tag(shortMnam, "MNAM", std::vector<std::uint8_t>(15, 0));
    CHECK(!decode_world_space(shortMnam.data(), shortMnam.size()).error.empty());

    std::vector<std::uint8_t> shortOnam;
    put_tag(shortOnam, "ONAM", std::vector<std::uint8_t>(11, 0));
    CHECK(!decode_world_space(shortOnam.data(), shortOnam.size()).error.empty());

    std::vector<std::uint8_t> shortNam0;
    put_tag(shortNam0, "NAM0", std::vector<std::uint8_t>(7, 0));
    CHECK(!decode_world_space(shortNam0.data(), shortNam0.size()).error.empty());
}

TEST_CASE(world_space_constructs_through_the_object_dispatch)
{
    register_world_space_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TestWorld"));
    put_tag(payload, "DATA", bytes({0x00}));
    put_tag(payload, "WNAM", u32le(0x000abc10)); // WNAM alone forces the parent-use mask to 0xffff
    put_tag(payload, "NAM0", point(-1.0f, -2.0f));
    put_tag(payload, "NAM9", point(3.0f, 4.0f));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(65, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 65u);
    CHECK_EQ(port_form_size(65), sizeof(TESWorldSpace));

    auto* world = static_cast<TESWorldSpace*>(form);
    CHECK_EQ(world->editor_id(), std::string("TestWorld"));
    CHECK_EQ(world->flags(), 0x00u);
    CHECK_EQ(world->parent_world(), 0x000abc10u);
    CHECK_EQ(world->parent_use_flags(), 0xffffu);
    CHECK_EQ(world->bounds().minX, -1.0f);
    CHECK_EQ(world->bounds().maxX, 3.0f);

    world->reset();
    CHECK_EQ(world->flags(), 0x01u);
    CHECK_EQ(world->parent_use_flags(), 0x00u);
    CHECK_EQ(world->bounds().minX, std::numeric_limits<float>::max());
    CHECK(world->editor_id().empty());
    form->~FormBase();

    // A rejected record never constructs a form and reports the decode failure.
    std::vector<std::uint8_t> badPayload;
    put_tag(badPayload, "DNAM", std::vector<std::uint8_t>(4, 0));
    alignas(FormBase) unsigned char badMemory[512] = {};
    error = nullptr;
    CHECK(construct_form(65, badMemory, badPayload.data(), badPayload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
