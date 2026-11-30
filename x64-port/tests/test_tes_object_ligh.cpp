#include "form_factory.hpp"
#include "tes_object_ligh.hpp"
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

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits;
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

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

// LightSourceData as the reference lays it out: time, radius, colour, flags, falloff, FOV.
std::vector<std::uint8_t> light_data(std::uint32_t time, std::uint32_t radius,
                                     const std::vector<std::uint8_t>& colour, std::uint32_t flags,
                                     float falloff, float fov)
{
    std::vector<std::uint8_t> data;
    put_u32(data, time);
    put_u32(data, radius);

    // GenDynamic (0x0050d810) reads the low three bytes; the fourth is kept verbatim.
    for (std::size_t i = 0; i < 4; ++i)
        data.push_back(i < colour.size() ? colour[i] : std::uint8_t{0});

    put_u32(data, flags);
    put_f32(data, falloff);
    put_f32(data, fov);
    return data;
}
} // namespace

TEST_CASE(decode_ligh_reads_data_colour_radius_and_flags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyLight"));
    put_tag(payload, "FULL", text("My Light"));
    put_tag(payload, "MODL", text("meshes\\lights\\light01.nif"));

    const std::vector<std::uint8_t> colour{0x11, 0x22, 0x33, 0x44};
    auto data = light_data(0x11223344, 0x00000123, colour, 0x00000021, 0.5f, 90.0f);
    put_tag(payload, "DATA", data);

    const auto fields = decode_ligh(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyLight"));
    CHECK_EQ(fields.fullName, std::string("My Light"));
    CHECK_EQ(fields.model, std::string("meshes\\lights\\light01.nif"));

    // Colour bytes are stored in file order; DATA's fourth byte is not an alpha the engine uses.
    CHECK_EQ(fields.colour[0], 0x11u);
    CHECK_EQ(fields.colour[1], 0x22u);
    CHECK_EQ(fields.colour[2], 0x33u);
    CHECK_EQ(fields.colour[3], 0x44u);
    CHECK_EQ(fields.radius, 0x123u);
    CHECK_EQ(fields.flags, 0x21u);
    CHECK(std::fabs(fields.falloffExponent - 0.5f) < 1e-6f);

    // 24 bytes is the LightSourceData; the value component starts at +0x18 and is absent here.
    CHECK_EQ(fields.value, 0);
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.fade, 1.0f);
    CHECK_EQ(fields.sound, 0u);
}

TEST_CASE(decode_ligh_reads_the_trailing_data_value)
{
    std::vector<std::uint8_t> payload;
    auto data = light_data(0, 256, {0x00, 0x80, 0xff, 0x00}, 0, 1.0f, 90.0f);
    put_u32(data, 0x00000064);   // TESValueForm (0x8c) from DATA+0x18
    put_f32(data, 2.5f);         // TESWeightForm from DATA+0x1c, intentionally dropped
    put_tag(payload, "DATA", data);

    const auto fields = decode_ligh(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.value, 100);
    CHECK_EQ(fields.radius, 256u);
    CHECK_EQ(fields.colour[1], 0x80u);
    CHECK_EQ(fields.colour[2], 0xffu);
}

TEST_CASE(decode_ligh_reads_fnam_as_the_fade_not_the_falloff)
{
    std::vector<std::uint8_t> payload;
    // Falloff exponent lives in DATA+0x10; FNAM is the fade written to fFade at 0xb4.
    put_tag(payload, "DATA", light_data(0, 64, {0, 0, 0, 0}, 0, 2.5f, 90.0f));
    std::vector<std::uint8_t> fnam;
    put_f32(fnam, 0.25f);
    put_tag(payload, "FNAM", fnam);

    const auto fields = decode_ligh(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(std::fabs(fields.falloffExponent - 2.5f) < 1e-6f);
    CHECK(std::fabs(fields.fade - 0.25f) < 1e-6f);
}

TEST_CASE(decode_ligh_replaces_a_zero_falloff)
{
    // TESObjectLIGH::Load (0x0050caf0) turns a zero DATA falloff into 1.0 after the chunk is read.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", light_data(0, 16, {0, 0, 0, 0}, 0, 0.0f, 0.0f));

    const auto fields = decode_ligh(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.falloffExponent, 1.0f);
}

TEST_CASE(decode_ligh_tolerates_missing_optional_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_ligh(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.colour[0], 0u);
    CHECK_EQ(fields.colour[3], 0u);
    CHECK_EQ(fields.radius, 0u);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.falloffExponent, 0.0f);   // Load clears it before the chunk loop
    CHECK_EQ(fields.fade, 1.0f);              // ResetFormData (0x0050c990)
    CHECK_EQ(fields.sound, 0u);
    CHECK_EQ(fields.value, 0);
}

TEST_CASE(decode_ligh_rejects_a_short_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(23, 0));

    const auto fields = decode_ligh(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);
}

TEST_CASE(decode_ligh_ignores_unknown_tags_and_reads_past_them)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "FULL", text("Past Unknown"));
    std::vector<std::uint8_t> rnam{0x34, 0x12, 0, 0};
    put_tag(payload, "SNAM", rnam);

    const auto fields = decode_ligh(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.fullName, std::string("Past Unknown"));
    CHECK_EQ(fields.sound, 0x1234u);
}

TEST_CASE(ligh_constructs_through_the_factory)
{
    register_ligh_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CrateLight"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "MODL", text("meshes\\lights\\crate.nif"));
    put_tag(payload, "FULL", text("Crate Light"));
    auto data = light_data(0, 128, {0x10, 0x20, 0x30, 0x00}, 0x00000001, 1.0f, 90.0f);
    put_u32(data, 7);
    put_tag(payload, "DATA", data);
    std::vector<std::uint8_t> fnam;
    put_f32(fnam, 0.75f);
    put_tag(payload, "FNAM", fnam);
    std::vector<std::uint8_t> snam{0x78, 0x56, 0x34, 0x12};
    put_tag(payload, "SNAM", snam);

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(30, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 30u);

    auto* ligh = static_cast<TESObjectLIGH*>(form);
    CHECK_EQ(ligh->editor_id(), std::string("CrateLight"));
    CHECK_EQ(ligh->model(), std::string("meshes\\lights\\crate.nif"));
    CHECK_EQ(ligh->full_name(), std::string("Crate Light"));
    CHECK(ligh->bounds().present);
    CHECK_EQ(ligh->bounds().max[2], 6);
    CHECK_EQ(ligh->colour()[0], 0x10u);
    CHECK_EQ(ligh->colour()[2], 0x30u);
    CHECK_EQ(ligh->radius(), 128u);
    CHECK_EQ(ligh->light_flags(), 1u);
    CHECK(ligh->is_dynamic());
    CHECK_EQ(ligh->falloff_exponent(), 1.0f);
    CHECK(std::fabs(ligh->fade() - 0.75f) < 1e-6f);
    CHECK_EQ(ligh->sound(), 0x12345678u);
    CHECK_EQ(ligh->value(), 7);
    form->~FormBase();
}

TEST_CASE(ligh_factory_refuses_a_malformed_record)
{
    register_ligh_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(20, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(30, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
