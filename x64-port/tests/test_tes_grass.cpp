#include "form_factory.hpp"
#include "tes_grass.hpp"
#include "test_support.hpp"

#include <cmath>
#include <cstddef>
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
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
}

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof bits);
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

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

// A 32-byte DATA block written at the reference's byte offsets.
std::vector<std::uint8_t> grass_data(std::uint8_t density, std::uint8_t minSlope, std::uint8_t maxSlope,
                                     std::uint16_t unitsFromSurface, std::uint32_t waterState,
                                     float positionRange, float heightRange, float wavePeriod,
                                     float waveAmplitude, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    data.push_back(density);            // +0x00
    data.push_back(minSlope);           // +0x01
    data.push_back(maxSlope);           // +0x02
    data.push_back(0xaa);               // +0x03 unknown
    put_u16(data, unitsFromSurface);    // +0x04
    put_u16(data, 0x0bad);              // +0x06 unknown
    put_u32(data, waterState);          // +0x08
    put_f32(data, positionRange);       // +0x0c
    put_f32(data, heightRange);         // +0x10
    put_f32(data, wavePeriod);          // +0x14
    put_f32(data, waveAmplitude);       // +0x18
    data.push_back(flags);              // +0x1c
    data.push_back(0x11);               // +0x1d
    data.push_back(0x22);               // +0x1e
    data.push_back(0x33);               // +0x1f
    return data;
}

bool near(float actual, float expected)
{
    return std::fabs(actual - expected) < 1e-6f;
}
} // namespace

TEST_CASE(grass_data_is_the_reference_32_byte_block)
{
    CHECK_EQ(sizeof(GrassData), 32u);
    CHECK_EQ(offsetof(GrassData, density), 0x00u);
    CHECK_EQ(offsetof(GrassData, minSlope), 0x01u);
    CHECK_EQ(offsetof(GrassData, maxSlope), 0x02u);
    CHECK_EQ(offsetof(GrassData, unitsFromSurface), 0x04u);
    CHECK_EQ(offsetof(GrassData, waterState), 0x08u);
    CHECK_EQ(offsetof(GrassData, positionRange), 0x0cu);
    CHECK_EQ(offsetof(GrassData, heightRange), 0x10u);
    CHECK_EQ(offsetof(GrassData, wavePeriod), 0x14u);
    CHECK_EQ(offsetof(GrassData, waveAmplitude), 0x18u);
    CHECK_EQ(offsetof(GrassData, flags), 0x1cu);

    // ResetFormData (0x00509ee0).
    const GrassData data;
    CHECK_EQ(data.density, 30u);
    CHECK_EQ(data.minSlope, 0u);
    CHECK_EQ(data.maxSlope, 90u);
    CHECK_EQ(data.unitsFromSurface, 0u);
    CHECK_EQ(data.waterState, GrassWaterState::AboveOnlyAtLeast);
    CHECK(near(data.positionRange, 32.0f));
    CHECK(near(data.heightRange, 0.2f));
    CHECK(near(data.wavePeriod, 0.5f));
    CHECK(near(data.waveAmplitude, 10.0f));
    CHECK_EQ(data.flags, 0u);
}

TEST_CASE(decode_grass_reads_the_data_block_at_each_offset)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0x7f));   // unknown tag is skipped
    put_tag(payload, "DATA", grass_data(77, 5, 60, 1234, 6, 12.5f, 0.75f, 2.25f, 3.75f, 0x05));

    const auto fields = decode_grass(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.density, 77u);
    CHECK_EQ(fields.data.minSlope, 5u);
    CHECK_EQ(fields.data.maxSlope, 60u);
    CHECK_EQ(fields.data.unknown3, 0xaau);
    CHECK_EQ(fields.data.unitsFromSurface, 1234u);
    CHECK_EQ(fields.data.unknown6, 0x0badu);
    CHECK_EQ(fields.data.waterState, GrassWaterState::BothAtMostAbove);
    CHECK(near(fields.data.positionRange, 12.5f));
    CHECK(near(fields.data.heightRange, 0.75f));
    CHECK(near(fields.data.wavePeriod, 2.25f));
    CHECK(near(fields.data.waveAmplitude, 3.75f));
    CHECK_EQ(fields.data.flags, 0x05u);
    CHECK_EQ(fields.data.unknown1D[0], 0x11u);
    CHECK_EQ(fields.data.unknown1D[1], 0x22u);
    CHECK_EQ(fields.data.unknown1D[2], 0x33u);
}

TEST_CASE(decode_grass_reads_editor_id_model_and_bounds)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyGrass"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 4, 5, 6));
    put_tag(payload, "MODL", text("grass\\shrub.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0xcc));   // texture list, not a path

    const auto fields = decode_grass(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyGrass"));
    CHECK_EQ(fields.model, std::string("grass\\shrub.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.max[2], 6);
}

TEST_CASE(decode_grass_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_grass(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.data.density, 30u);
    CHECK_EQ(fields.data.minSlope, 0u);
    CHECK_EQ(fields.data.maxSlope, 90u);
    CHECK_EQ(fields.data.waterState, GrassWaterState::AboveOnlyAtLeast);
    CHECK(near(fields.data.positionRange, 32.0f));
    CHECK(near(fields.data.heightRange, 0.2f));
    CHECK(near(fields.data.wavePeriod, 0.5f));
    CHECK(near(fields.data.waveAmplitude, 10.0f));
    CHECK_EQ(fields.data.flags, 0u);
}

TEST_CASE(decode_grass_rejects_short_fixed_size_chunks)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", std::vector<std::uint8_t>(31, 0));
        const auto fields = decode_grass(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("DATA") != std::string::npos);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));
        const auto fields = decode_grass(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("OBND") != std::string::npos);
    }
}

TEST_CASE(decode_grass_reports_a_truncated_subrecord)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("X"));
    payload.push_back('D');
    payload.push_back('A');
    const auto fields = decode_grass(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(grass_constructs_through_the_factory)
{
    register_grass_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ShrubGrass"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 3, 4, 5));
    put_tag(payload, "MODL", text("grass\\shrub.nif"));
    put_tag(payload, "DATA", grass_data(42, 10, 45, 256, 2, 100.0f, 0.5f, 1.5f, 4.0f, 0x04));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(36, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 36u);

    auto* grass = static_cast<TESGrass*>(form);
    CHECK_EQ(grass->editor_id(), std::string("ShrubGrass"));
    CHECK_EQ(grass->model(), std::string("grass\\shrub.nif"));
    CHECK(grass->bounds().present);
    CHECK_EQ(grass->bounds().max[2], 5);
    CHECK_EQ(grass->data().density, 42u);
    CHECK_EQ(grass->data().minSlope, 10u);
    CHECK_EQ(grass->data().maxSlope, 45u);
    CHECK_EQ(grass->data().unitsFromSurface, 256u);
    CHECK_EQ(grass->data().waterState, GrassWaterState::BelowOnlyAtLeast);
    CHECK(near(grass->data().positionRange, 100.0f));
    CHECK(near(grass->data().heightRange, 0.5f));
    CHECK(near(grass->data().wavePeriod, 1.5f));
    CHECK(near(grass->data().waveAmplitude, 4.0f));
    CHECK_EQ(grass->data().flags, 0x04u);
    form->~FormBase();
}

TEST_CASE(grass_factory_refuses_a_malformed_record)
{
    register_grass_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(36, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
