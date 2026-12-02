#include "form_factory.hpp"
#include "tes_object_land.hpp"
#include "test_support.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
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
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32(out, bits);
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> bytes(std::initializer_list<std::uint8_t> values)
{
    return std::vector<std::uint8_t>(values);
}

bool approx(float actual, float expected)
{
    return std::fabs(actual - expected) < 1e-5f;
}

// A 33x33 VHGT with a known pattern: row 0 is 0 then 4s, rows 1+ are -2. The reference's row restart
// means row 1 column 0 is row 0 column 0 plus the first delta, not the whole previous row's sum.
std::vector<std::uint8_t> known_vhgt()
{
    std::vector<std::uint8_t> deltas(LandFields::kVertexCount, 0);
    deltas[1] = 4;
    deltas[33] = static_cast<std::uint8_t>(-2);

    std::vector<std::uint8_t> data;
    put_f32(data, 0.0f);
    data.insert(data.end(), deltas.begin(), deltas.end());
    data.insert(data.end(), 3, 0);
    return data;
}
} // namespace

TEST_CASE(decode_land_reconstructs_vhgt_rows)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", bytes({0x01, 0x00, 0x00, 0x00}));
    put_tag(payload, "VHGT", known_vhgt());

    const auto fields = decode_land(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.flags, 1u);

    // z = trunc(h) << 3 over the whole grid: 0, 32 and -16. The extents midpoint is 8.
    CHECK_EQ(fields.heightOffset, 8.0f);
    CHECK_EQ(fields.height_at(0), -8.0f);       // 0 * 8 - 8
    CHECK_EQ(fields.height_at(1), 24.0f);       // 4 * 8 - 8
    CHECK_EQ(fields.height_at(32), 24.0f);
    CHECK_EQ(fields.height_at(33), -24.0f);     // -2 * 8 - 8
    CHECK_EQ(fields.height_at(34), -24.0f);
    CHECK_EQ(fields.height_at(66), -24.0f);

    // Adding the offset back gives the absolute game-unit height.
    CHECK_EQ(fields.height_at(0) + fields.heightOffset, 0.0f);
    CHECK_EQ(fields.height_at(1) + fields.heightOffset, 32.0f);
}

TEST_CASE(decode_land_scales_normals_and_colours)
{
    std::vector<std::uint8_t> normals(LandFields::kNormalBytes, 0);
    normals[2] = 127;    // vertex 0: (0, 0, 127)
    normals[3] = 127;    // vertex 1: (127, 0, 0)
    normals[7] = 127;    // vertex 2: (0, 127, 127)
    normals[8] = 127;

    std::vector<std::uint8_t> colours(LandFields::kColourBytes, 0);
    colours[0] = 255;
    colours[1] = 128;

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", bytes({0x03, 0x00, 0x00, 0x00}));
    put_tag(payload, "VNML", normals);
    put_tag(payload, "VCLR", colours);

    const auto fields = decode_land(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.flags, 3u);

    CHECK(approx(fields.normal_at(0, 0), 0.0f));
    CHECK(approx(fields.normal_at(0, 2), 1.0f));
    CHECK(approx(fields.normal_at(1, 0), 1.0f));
    CHECK(approx(fields.normal_at(2, 1), 0.70710678f));
    CHECK(approx(fields.normal_at(2, 2), 0.70710678f));

    CHECK(approx(fields.colour_at(0, 0), 1.0f));
    CHECK(approx(fields.colour_at(0, 1), 128.0f / 255.0f));
    CHECK(approx(fields.colour_at(0, 2), 0.0f));
}

TEST_CASE(decode_land_reads_data_flags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", bytes({0x0a, 0x00, 0x00, 0x00}));

    const auto fields = decode_land(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.flags, 0x0au);
}

TEST_CASE(decode_land_rejects_short_vhgt)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", bytes({0x01, 0x00, 0x00, 0x00}));
    put_tag(payload, "VHGT", std::vector<std::uint8_t>(100, 0));

    CHECK(!decode_land(payload.data(), payload.size()).error.empty());
}

TEST_CASE(decode_land_reads_texture_entries)
{
    std::vector<std::uint8_t> base;
    put_u32(base, 0x12345678);
    base.push_back(1);
    base.push_back(0);
    put_u16(base, 0);

    std::vector<std::uint8_t> additional;
    put_u32(additional, 0x9abcdef0);
    additional.push_back(2);
    additional.push_back(0);
    put_u16(additional, 3);

    std::vector<std::uint8_t> vertices;
    put_u16(vertices, 10);
    put_u16(vertices, 0);
    put_f32(vertices, 0.5f);
    put_u16(vertices, 20);
    put_u16(vertices, 0);
    put_f32(vertices, 150.0f);   // percentage, so 1.5 after decoding

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", bytes({0x04, 0x00, 0x00, 0x00}));
    put_tag(payload, "BTXT", base);
    put_tag(payload, "ATXT", additional);
    put_tag(payload, "VTXT", vertices);

    const auto fields = decode_land(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.baseTextures.size(), 1u);
    CHECK_EQ(fields.baseTextures[0].texture, 0x12345678u);
    CHECK_EQ(fields.baseTextures[0].quadrant, 1u);

    CHECK_EQ(fields.additionalTextures.size(), 1u);
    CHECK_EQ(fields.additionalTextures[0].texture, 0x9abcdef0u);
    CHECK_EQ(fields.additionalTextures[0].quadrant, 2u);
    CHECK_EQ(fields.additionalTextures[0].layer, 3u);

    CHECK_EQ(fields.vertexTextures.size(), 2u);
    CHECK_EQ(fields.vertexTextures[0].quadrant, 2u);
    CHECK_EQ(fields.vertexTextures[0].layer, 3u);
    CHECK_EQ(fields.vertexTextures[0].position, 10u);
    CHECK_EQ(fields.vertexTextures[0].opacity, 0.5f);
    CHECK_EQ(fields.vertexTextures[1].position, 20u);
    CHECK_EQ(fields.vertexTextures[1].opacity, 1.5f);
}

TEST_CASE(land_constructs_through_the_object_dispatch)
{
    register_land_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", bytes({0x01, 0x00, 0x00, 0x00}));
    put_tag(payload, "VHGT", known_vhgt());

    alignas(TESObjectLAND) unsigned char memory[sizeof(TESObjectLAND)] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(66, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 66u);

    auto* land = static_cast<TESObjectLAND*>(form);
    CHECK_EQ(land->flags(), 1u);
    CHECK(land->has_heights());
    CHECK_EQ(land->height_at(0), -8.0f);
    CHECK_EQ(land->height_at(1), 24.0f);
    CHECK_EQ(land->absolute_height(1), 32.0f);
    land->~TESObjectLAND();
}
