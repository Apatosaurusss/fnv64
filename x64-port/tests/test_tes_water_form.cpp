#include "form_factory.hpp"
#include "tes_water_form.hpp"
#include "test_support.hpp"

#include <cmath>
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

void set_f32(std::vector<std::uint8_t>& data, std::size_t offset, float value)
{
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    for (int i = 0; i < 4; ++i)
        data[offset + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(bits >> (i * 8));
}

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

std::vector<std::uint8_t> water_block()
{
    return std::vector<std::uint8_t>(WaterData::kWireSize, 0);
}

bool approx(float actual, float expected)
{
    return std::fabs(actual - expected) < 1e-6f;
}
} // namespace

TEST_CASE(decode_water_reads_the_visual_block)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("WaterType"));

    auto block = water_block();
    set_f32(block, 0x10, 12.5f);    // sun power
    set_f32(block, 0x14, 0.75f);    // reflectivity
    set_f32(block, 0x18, 0.125f);   // fresnel
    set_f32(block, 0x20, 64.0f);    // above-water fog near
    set_f32(block, 0x24, 4096.0f);  // above-water fog far
    block[0x28] = 0x11;             // shallow colour
    block[0x29] = 0x22;
    block[0x2a] = 0x33;
    block[0x2b] = 0x44;
    block[0x2c] = 0x55;             // deep colour
    block[0x2d] = 0x66;
    block[0x2e] = 0x77;
    block[0x2f] = 0x88;
    block[0x30] = 0x99;             // reflection colour
    block[0x31] = 0xaa;
    block[0x32] = 0xbb;
    block[0x33] = 0xcc;
    block[0x34] = 3;                // splatter mode
    set_f32(block, 0x38, 0.25f);    // rain force
    set_f32(block, 0x7c, 8.0f);     // depth falloff start
    set_f32(block, 0x80, 32.0f);    // depth falloff end
    set_f32(block, 0x84, 0.5f);     // above-water fog amount
    set_f32(block, 0x8c, 0.25f);    // underwater fog amount
    set_f32(block, 0x90, 16.0f);    // underwater fog near
    set_f32(block, 0x94, 2048.0f);  // underwater fog far
    set_f32(block, 0x9c, 64.0f);    // shininess
    set_f32(block, 0xa0, 2.0f);     // reflection HDR multiplier
    put_tag(payload, "DATA", block);

    const auto fields = decode_water(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("WaterType"));

    CHECK(approx(fields.data.sunPower, 12.5f));
    CHECK(approx(fields.data.reflectivityAmount, 0.75f));
    CHECK(approx(fields.data.fresnelAmount, 0.125f));
    CHECK(approx(fields.data.aboveWaterFogNear, 64.0f));
    CHECK(approx(fields.data.aboveWaterFogFar, 4096.0f));

    CHECK_EQ(fields.data.shallowColour.red, 0x11u);
    CHECK_EQ(fields.data.shallowColour.green, 0x22u);
    CHECK_EQ(fields.data.shallowColour.blue, 0x33u);
    CHECK_EQ(fields.data.shallowColour.alpha, 0x44u);
    CHECK_EQ(fields.data.deepColour.red, 0x55u);
    CHECK_EQ(fields.data.deepColour.alpha, 0x88u);
    CHECK_EQ(fields.data.reflectionColour.red, 0x99u);
    CHECK_EQ(fields.data.reflectionColour.blue, 0xbbu);
    CHECK_EQ(fields.data.splatterMode, 3u);

    CHECK(approx(fields.data.rainForce, 0.25f));
    CHECK(approx(fields.data.normalsDepthFalloffStart, 8.0f));
    CHECK(approx(fields.data.normalsDepthFalloffEnd, 32.0f));
    CHECK(approx(fields.data.aboveWaterFogAmount, 0.5f));
    CHECK(approx(fields.data.underwaterFogAmount, 0.25f));
    CHECK(approx(fields.data.underwaterFogNear, 16.0f));
    CHECK(approx(fields.data.underwaterFogFar, 2048.0f));
    CHECK(approx(fields.data.shininess, 64.0f));
    CHECK(approx(fields.data.reflectionHdrMultiplier, 2.0f));
}

TEST_CASE(decode_water_data_resets_the_trailing_parameters)
{
    // The DATA branch of 0x0057ef80 resets the last six WaterShaderSettings values after reading the block.
    std::vector<std::uint8_t> payload;
    auto block = water_block();
    set_f32(block, 0xac, 1.0f);
    set_f32(block, 0xb0, 2.0f);
    set_f32(block, 0xb4, 3.0f);
    set_f32(block, 0xb8, 4.0f);
    set_f32(block, 0xbc, 5.0f);
    set_f32(block, 0xc0, 6.0f);
    put_tag(payload, "DATA", block);

    const auto fields = decode_water(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(approx(fields.data.layer1UvScale, 100.0f));
    CHECK(approx(fields.data.layer2UvScale, 100.0f));
    CHECK(approx(fields.data.layer3UvScale, 100.0f));
    CHECK(approx(fields.data.layer1AmplitudeScale, 1.0f));
    CHECK(approx(fields.data.layer2AmplitudeScale, 0.5f));
    CHECK(approx(fields.data.layer3AmplitudeScale, 0.25f));
}

TEST_CASE(decode_water_reads_dnam_verbatim)
{
    // DNAM is GetChunkData(&Data, 196); unlike DATA it does not reset the trailing parameters.
    std::vector<std::uint8_t> payload;
    auto block = water_block();
    set_f32(block, 0xac, 11.0f);
    set_f32(block, 0xb0, 12.0f);
    set_f32(block, 0xb4, 13.0f);
    set_f32(block, 0xb8, 14.0f);
    set_f32(block, 0xbc, 15.0f);
    set_f32(block, 0xc0, 16.0f);
    put_tag(payload, "DNAM", block);

    const auto fields = decode_water(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(approx(fields.data.layer1UvScale, 11.0f));
    CHECK(approx(fields.data.layer2UvScale, 12.0f));
    CHECK(approx(fields.data.layer3UvScale, 13.0f));
    CHECK(approx(fields.data.layer1AmplitudeScale, 14.0f));
    CHECK(approx(fields.data.layer2AmplitudeScale, 15.0f));
    CHECK(approx(fields.data.layer3AmplitudeScale, 16.0f));
}

TEST_CASE(decode_water_reads_strings_bytes_and_form_ids)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("WaterType"));
    put_tag(payload, "FULL", text("Water Type"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "NNAM", text("textures\\water\\noise.dds"));
    put_tag(payload, "ANAM", {0x40});
    put_tag(payload, "FNAM", {0x03});
    put_tag(payload, "MNAM", text("WaterMat"));
    std::vector<std::uint8_t> snam{0x44, 0x33, 0x22, 0x11};
    put_tag(payload, "SNAM", snam);
    std::vector<std::uint8_t> xnam{0x88, 0x77, 0x66, 0x55};
    put_tag(payload, "XNAM", xnam);
    std::vector<std::uint8_t> gnam;
    put_u32(gnam, 0x0000000a);
    put_u32(gnam, 0x0000000b);
    put_u32(gnam, 0x0000000c);
    put_tag(payload, "GNAM", gnam);

    const auto fields = decode_water(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.fullName, std::string("Water Type"));
    CHECK_EQ(fields.noiseMap, std::string("textures\\water\\noise.dds"));
    CHECK_EQ(fields.opacity, 0x40u);
    CHECK_EQ(fields.flags, 0x03u);
    CHECK_EQ(fields.material, std::string("WaterMat"));
    CHECK_EQ(fields.sound, 0x11223344u);
    CHECK_EQ(fields.actorEffect, 0x55667788u);
    CHECK_EQ(fields.relatedWaters[0], 0x0000000au);
    CHECK_EQ(fields.relatedWaters[1], 0x0000000bu);
    CHECK_EQ(fields.relatedWaters[2], 0x0000000cu);
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.max[2], 6);

    TESWaterForm form(fields);
    CHECK_EQ(form.form_type(), 78u);
    CHECK(form.causes_damage());
    CHECK(form.is_reflective());
    CHECK(form.is_dangerous());
    CHECK(approx(form.opacity_ratio(), 0.64f));
    CHECK_EQ(form.sound(), 0x11223344u);
    CHECK_EQ(form.actor_effect(), 0x55667788u);
}

TEST_CASE(decode_water_defaults_match_reset_form_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_water(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.opacity, 0x4bu);          // ResetFormData (0x0057ef10), 75
    CHECK_EQ(fields.flags, 0u);
    CHECK(fields.noiseMap.empty());
    CHECK(fields.material.empty());
    CHECK_EQ(fields.sound, 0u);
    CHECK_EQ(fields.actorEffect, 0u);
    CHECK_EQ(fields.relatedWaters[0], 0u);
    CHECK(!fields.bounds.present);

    // WaterShaderSettings::Initialize (0x0057e9c0).
    CHECK(approx(fields.data.unknown0, 0.1f));
    CHECK(approx(fields.data.unknown1, 90.0f));
    CHECK(approx(fields.data.unknown2, 0.5f));
    CHECK(approx(fields.data.unknown3, 1.0f));
    CHECK(approx(fields.data.sunPower, 50.0f));
    CHECK(approx(fields.data.reflectivityAmount, 0.5f));
    CHECK(approx(fields.data.fresnelAmount, 0.025f));
    CHECK_EQ(fields.data.shallowColour.green, 128u);
    CHECK_EQ(fields.data.shallowColour.blue, 128u);
    CHECK_EQ(fields.data.deepColour.blue, 25u);
    CHECK_EQ(fields.data.reflectionColour.red, 255u);
    CHECK_EQ(fields.data.reflectionColour.blue, 255u);
    CHECK(approx(fields.data.rainForce, 0.1f));
    CHECK(approx(fields.data.rainVelocity, 0.6f));
    CHECK(approx(fields.data.rainFalloff, 0.985f));
    CHECK(approx(fields.data.rainDampner, 2.0f));
    CHECK(approx(fields.data.displacementStartingSize, 0.01f));
    CHECK(approx(fields.data.displacementDampner, 10.0f));
    CHECK(approx(fields.data.rainStartingSize, 0.05f));
    CHECK(approx(fields.data.normalsNoiseScale, 1.0f));
    CHECK(approx(fields.data.aboveWaterFogAmount, 1.0f));
    CHECK(approx(fields.data.normalsUvScale, 500.0f));
    CHECK(approx(fields.data.underwaterFogAmount, 1.0f));
    CHECK(approx(fields.data.underwaterFogFar, 1000.0f));
    CHECK(approx(fields.data.distortionAmount, 250.0f));
    CHECK(approx(fields.data.shininess, 100.0f));
    CHECK(approx(fields.data.reflectionHdrMultiplier, 1.0f));
    CHECK(approx(fields.data.lightRadius, 10000.0f));
    CHECK(approx(fields.data.lightBrightness, 1.0f));
    CHECK(approx(fields.data.layer1UvScale, 100.0f));
    CHECK(approx(fields.data.layer2UvScale, 100.0f));
    CHECK(approx(fields.data.layer3UvScale, 100.0f));
    CHECK(approx(fields.data.layer1AmplitudeScale, 0.0f));
    CHECK(approx(fields.data.layer2AmplitudeScale, 0.0f));
    CHECK(approx(fields.data.layer3AmplitudeScale, 0.0f));

    // Constructor defaults from 0x0057eba0 (not record fields).
    TESWaterForm form;
    CHECK_EQ(form.form_type(), 78u);
    CHECK_EQ(form.noise_frequency_x(), 9u);
    CHECK_EQ(form.noise_frequency_y(), 9u);
    CHECK_EQ(form.noise_octaves(), 4);
    CHECK(approx(form.noise_amplitude(), 0.5f));
    CHECK(approx(form.noise_lacunarity(), 2.0f));
    CHECK(approx(form.noise_bias(), 0.5f));
    CHECK(approx(form.noise_gain(), 0.5f));
    CHECK(approx(form.opacity_ratio(), 0.75f));
}

TEST_CASE(decode_water_zero_fills_a_short_data)
{
    // GetChunkData zero-fills the 196-byte block; a one-byte-short chunk decodes as zeros, then DATA's six trailing
    // parameters are reset.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(WaterData::kWireSize - 1, 0));

    const auto fields = decode_water(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.unknown0, 0.0f);
    CHECK_EQ(fields.data.sunPower, 0.0f);
    CHECK_EQ(fields.data.shininess, 0.0f);
    CHECK_EQ(fields.data.layer1UvScale, 100.0f);
    CHECK_EQ(fields.data.layer2UvScale, 100.0f);
    CHECK_EQ(fields.data.layer3UvScale, 100.0f);
    CHECK_EQ(fields.data.layer1AmplitudeScale, 1.0f);
    CHECK_EQ(fields.data.layer2AmplitudeScale, 0.5f);
    CHECK_EQ(fields.data.layer3AmplitudeScale, 0.25f);

    // The legacy 2-byte damage shape is discarded and the initialized data survives untouched.
    std::vector<std::uint8_t> legacy;
    put_tag(legacy, "DATA", std::vector<std::uint8_t>(2, 0));
    const auto legacyFields = decode_water(legacy.data(), legacy.size());
    CHECK(legacyFields.error.empty());
    CHECK_EQ(legacyFields.data.sunPower, 50.0f);
    CHECK_EQ(legacyFields.data.layer1UvScale, 100.0f);
}

TEST_CASE(decode_water_zero_fills_a_short_dnam_and_rejects_short_form_ids)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", std::vector<std::uint8_t>(WaterData::kWireSize - 1, 0));
    const auto dnam = decode_water(payload.data(), payload.size());
    CHECK(dnam.error.empty());
    CHECK_EQ(dnam.data.unknown0, 0.0f);
    CHECK_EQ(dnam.data.shininess, 0.0f);
    CHECK_EQ(dnam.data.layer1UvScale, 0.0f);

    std::vector<std::uint8_t> gnamPayload;
    put_tag(gnamPayload, "GNAM", std::vector<std::uint8_t>(11, 0));
    const auto gnam = decode_water(gnamPayload.data(), gnamPayload.size());
    CHECK(!gnam.error.empty());
    CHECK(gnam.error.find("GNAM") != std::string::npos);

    std::vector<std::uint8_t> snamPayload;
    put_tag(snamPayload, "SNAM", std::vector<std::uint8_t>(3, 0));
    const auto snam = decode_water(snamPayload.data(), snamPayload.size());
    CHECK(!snam.error.empty());
}

TEST_CASE(decode_water_ignores_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "FULL", text("Past Unknown"));
    put_tag(payload, "ANAM", {0x4b});
    put_tag(payload, "FNAM", {0x01});

    const auto fields = decode_water(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.fullName, std::string("Past Unknown"));
    CHECK_EQ(fields.opacity, 0x4bu);
    CHECK((fields.flags & 0x01u) != 0);   // Causes Damage
    CHECK((fields.flags & 0x02u) == 0);   // not Reflective
}

TEST_CASE(water_constructs_through_the_factory)
{
    register_water_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CaveWater"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 4, 8, 12));
    put_tag(payload, "FULL", text("Cave Water"));
    put_tag(payload, "NNAM", text("textures\\water\\cave.dds"));
    put_tag(payload, "ANAM", {0x20});
    put_tag(payload, "FNAM", {0x02});
    put_tag(payload, "MNAM", text("CaveMat"));
    std::vector<std::uint8_t> snam{0x01, 0x02, 0x03, 0x04};
    put_tag(payload, "SNAM", snam);
    std::vector<std::uint8_t> xnam{0x05, 0x06, 0x07, 0x08};
    put_tag(payload, "XNAM", xnam);
    std::vector<std::uint8_t> gnam;
    put_u32(gnam, 0x11);
    put_u32(gnam, 0x22);
    put_u32(gnam, 0x33);
    put_tag(payload, "GNAM", gnam);
    auto block = water_block();
    set_f32(block, 0x9c, 42.0f);
    set_f32(block, 0xac, 77.0f);
    put_tag(payload, "DNAM", block);

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(78, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 78u);

    auto* water = static_cast<TESWaterForm*>(form);
    CHECK_EQ(water->editor_id(), std::string("CaveWater"));
    CHECK_EQ(water->full_name(), std::string("Cave Water"));
    CHECK_EQ(water->noise_map(), std::string("textures\\water\\cave.dds"));
    CHECK_EQ(water->material(), std::string("CaveMat"));
    CHECK_EQ(water->opacity(), 0x20u);
    CHECK_EQ(water->water_flags(), 0x02u);
    CHECK(water->is_reflective());
    CHECK(!water->causes_damage());
    CHECK(water->bounds().present);
    CHECK_EQ(water->bounds().max[1], 8);
    CHECK_EQ(water->sound(), 0x04030201u);
    CHECK_EQ(water->actor_effect(), 0x08070605u);
    CHECK_EQ(water->related_waters()[0], 0x11u);
    CHECK_EQ(water->related_waters()[2], 0x33u);
    CHECK(approx(water->data().shininess, 42.0f));
    CHECK(approx(water->data().layer1UvScale, 77.0f));
    CHECK_EQ(water->noise_frequency_x(), 9u);
    form->~FormBase();
}

TEST_CASE(water_factory_refuses_a_malformed_record)
{
    register_water_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "GNAM", std::vector<std::uint8_t>(11, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(78, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
