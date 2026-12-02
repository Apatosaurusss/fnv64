#include "form_factory.hpp"
#include "tes_image_space.hpp"
#include "test_support.hpp"

#include <cmath>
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
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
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

void set_u32(std::vector<std::uint8_t>& data, std::size_t offset, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        data[offset + shift / 8] = static_cast<std::uint8_t>((value >> shift) & 0xff);
}

void set_f32(std::vector<std::uint8_t>& data, std::size_t offset, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    set_u32(data, offset, bits);
}

// The 152-byte DNAM block, written field by field at the reference offsets.
std::vector<std::uint8_t> dnam()
{
    std::vector<std::uint8_t> data(ImgsData::kSize, 0);

    set_f32(data, 0x00, 0.5f);    // HDR eye adapt speed
    set_f32(data, 0x04, 7.0f);    // blur radius
    set_f32(data, 0x08, 2.0f);    // blur passes
    set_f32(data, 0x0c, 1.25f);   // emissive mult
    set_f32(data, 0x10, 1.5f);    // target luminance
    set_f32(data, 0x14, 2.0f);    // upper luminance clamp
    set_f32(data, 0x18, 1.75f);   // bright scale
    set_f32(data, 0x1c, 0.8f);    // bright clamp
    set_f32(data, 0x20, 0.25f);   // luminance ramp no tex
    set_f32(data, 0x24, 0.1f);    // luminance ramp min
    set_f32(data, 0x28, 0.9f);    // luminance ramp max
    set_f32(data, 0x2c, 0.65f);   // sunlight dimmer
    set_f32(data, 0x30, 0.55f);   // grass dimmer
    set_f32(data, 0x34, 0.45f);   // tree dimmer
    set_f32(data, 0x38, 0.35f);   // skin dimmer

    set_f32(data, 0x3c, 4.5f);    // bloom blur radius
    set_f32(data, 0x40, 0.6f);    // bloom alpha mult interior
    set_f32(data, 0x44, 0.7f);    // bloom alpha mult exterior

    set_f32(data, 0x48, 5.5f);    // get hit blur radius
    set_f32(data, 0x4c, 6.5f);    // get hit blur damping constant
    set_f32(data, 0x50, 7.5f);    // get hit damping constant

    set_f32(data, 0x54, 0.9f);    // night eye tint red
    set_f32(data, 0x58, 0.8f);    // night eye tint green
    set_f32(data, 0x5c, 0.7f);    // night eye tint blue
    set_f32(data, 0x60, 0.6f);    // night eye brightness

    set_f32(data, 0x64, 1.1f);    // cinematic saturation
    set_f32(data, 0x68, 0.5f);    // contrast average luminance
    set_f32(data, 0x6c, 2.2f);    // contrast value
    set_f32(data, 0x70, 1.3f);    // cinematic brightness
    set_f32(data, 0x74, 0.2f);    // cinematic tint red
    set_f32(data, 0x78, 0.3f);    // cinematic tint green
    set_f32(data, 0x7c, 0.4f);    // cinematic tint blue
    set_f32(data, 0x80, 0.75f);   // cinematic tint value

    set_u32(data, 0x84, 0x11111111);
    set_u32(data, 0x88, 0x22222222);
    set_u32(data, 0x8c, 0x33333333);
    set_u32(data, 0x90, 0x44444444);
    data[0x94] = static_cast<std::uint8_t>(kImgsFlagSaturation | kImgsFlagTint);
    data[0x95] = 0xaa;
    data[0x96] = 0xbb;
    data[0x97] = 0xcc;
    return data;
}
} // namespace

TEST_CASE(decode_image_space_reads_every_dnam_field)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("DefaultImageSpace"));
    put_tag(payload, "DNAM", dnam());

    const auto fields = decode_image_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("DefaultImageSpace"));

    // HDR set.
    CHECK_EQ(fields.data.eyeAdaptSpeed, 0.5f);
    CHECK_EQ(fields.data.blurRadius, 7.0f);
    CHECK_EQ(fields.data.blurPasses, 2.0f);
    CHECK_EQ(fields.data.emissiveMult, 1.25f);
    CHECK_EQ(fields.data.targetLuminance, 1.5f);
    CHECK_EQ(fields.data.upperLuminanceClamp, 2.0f);
    CHECK_EQ(fields.data.brightScale, 1.75f);
    CHECK_EQ(fields.data.brightClamp, 0.8f);
    CHECK_EQ(fields.data.luminanceRampNoTex, 0.25f);
    CHECK_EQ(fields.data.luminanceRampMin, 0.1f);
    CHECK_EQ(fields.data.luminanceRampMax, 0.9f);
    CHECK_EQ(fields.data.sunlightDimmer, 0.65f);
    CHECK_EQ(fields.data.grassDimmer, 0.55f);
    CHECK_EQ(fields.data.treeDimmer, 0.45f);
    CHECK_EQ(fields.data.skinDimmer, 0.35f);

    // Bloom set.
    CHECK_EQ(fields.data.bloomBlurRadius, 4.5f);
    CHECK_EQ(fields.data.bloomAlphaMultInterior, 0.6f);
    CHECK_EQ(fields.data.bloomAlphaMultExterior, 0.7f);

    // Get Hit set.
    CHECK_EQ(fields.data.getHitBlurRadius, 5.5f);
    CHECK_EQ(fields.data.getHitBlurDampingConstant, 6.5f);
    CHECK_EQ(fields.data.getHitDampingConstant, 7.5f);

    // Night Eye set (m_afFourthParameterSet, the group Endian forgets).
    CHECK_EQ(fields.data.nightEyeTintRed, 0.9f);
    CHECK_EQ(fields.data.nightEyeTintGreen, 0.8f);
    CHECK_EQ(fields.data.nightEyeTintBlue, 0.7f);
    CHECK_EQ(fields.data.nightEyeBrightness, 0.6f);

    // Cinematic set.
    CHECK_EQ(fields.data.cinematicSaturation, 1.1f);
    CHECK_EQ(fields.data.cinematicContrastAverageLuminance, 0.5f);
    CHECK_EQ(fields.data.cinematicContrast, 2.2f);
    CHECK_EQ(fields.data.cinematicBrightness, 1.3f);
    CHECK_EQ(fields.data.cinematicTintRed, 0.2f);
    CHECK_EQ(fields.data.cinematicTintGreen, 0.3f);
    CHECK_EQ(fields.data.cinematicTintBlue, 0.4f);
    CHECK_EQ(fields.data.cinematicTintValue, 0.75f);

    // Unused words, flags and trailing bytes still round-trip.
    CHECK_EQ(fields.data.unused[0], 0x11111111u);
    CHECK_EQ(fields.data.unused[1], 0x22222222u);
    CHECK_EQ(fields.data.unused[2], 0x33333333u);
    CHECK_EQ(fields.data.unused[3], 0x44444444u);
    CHECK_EQ(fields.data.flags, static_cast<std::uint8_t>(kImgsFlagSaturation | kImgsFlagTint));
    CHECK_EQ(fields.data.unusedTail[0], 0xaau);
    CHECK_EQ(fields.data.unusedTail[1], 0xbbu);
    CHECK_EQ(fields.data.unusedTail[2], 0xccu);

    // The wire block is exactly 0x98 bytes.
    CHECK_EQ(sizeof(ImgsData), 0x98u);
}

TEST_CASE(decode_image_space_defaults_are_zeroed)
{
    // ResetFormData memsets Data, so a record without DNAM keeps a zero block.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NoData"));

    const auto fields = decode_image_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("NoData"));
    CHECK_EQ(fields.data.eyeAdaptSpeed, 0.0f);
    CHECK_EQ(fields.data.targetLuminance, 0.0f);
    CHECK_EQ(fields.data.sunlightDimmer, 0.0f);
    CHECK_EQ(fields.data.bloomBlurRadius, 0.0f);
    CHECK_EQ(fields.data.nightEyeTintRed, 0.0f);
    CHECK_EQ(fields.data.cinematicSaturation, 0.0f);
    CHECK_EQ(fields.data.cinematicTintValue, 0.0f);
    CHECK_EQ(fields.data.unused[3], 0u);
    CHECK_EQ(fields.data.flags, 0u);

    TESImageSpace fresh;
    CHECK_EQ(fresh.form_type(), 83u);
    CHECK(fresh.editor_id().empty());
    CHECK_EQ(fresh.data().blurRadius, 0.0f);
    CHECK_EQ(fresh.data().skinDimmer, 0.0f);
    CHECK_EQ(fresh.data().cinematicContrast, 0.0f);
}

TEST_CASE(decode_image_space_zero_fills_short_dnam)
{
    // One byte short of the 0x98-byte block: GetChunkData zero-fills the destination, so only the bytes actually
    // present decode and the rest stay zero.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{0x00, 0x00, 0x80, 0x3f});

    auto fields = decode_image_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.eyeAdaptSpeed, 1.0f);
    CHECK_EQ(fields.data.blurRadius, 0.0f);
    CHECK_EQ(fields.data.sunlightDimmer, 0.0f);
    CHECK_EQ(fields.data.flags, 0u);

    // A legacy 0x94-byte block is expanded: the dword at +0x38 becomes 1.0f and the source tail shifts to +0x3C.
    std::vector<std::uint8_t> legacy;
    put_tag(legacy, "DNAM", std::vector<std::uint8_t>(0x94, 0));
    fields = decode_image_space(legacy.data(), legacy.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.flags, 0u);
    CHECK_EQ(fields.data.skinDimmer, 1.0f);
    CHECK_EQ(fields.data.bloomBlurRadius, 0.0f);
}

TEST_CASE(decode_image_space_ignores_unknown_tags_and_long_dnam)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0)); // TESForm::readOBNDSubRecord, no member here
    put_tag(payload, "EDID", text("PastUnknown"));

    auto data = dnam();
    data.push_back(0x5a);  // past the struct: Load copies 0x98 bytes and ignores the rest
    data.push_back(0x5b);
    put_tag(payload, "DNAM", data);

    const auto fields = decode_image_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("PastUnknown"));
    CHECK_EQ(fields.data.eyeAdaptSpeed, 0.5f);
    CHECK_EQ(fields.data.cinematicTintBlue, 0.4f);
    CHECK_EQ(fields.data.flags, static_cast<std::uint8_t>(kImgsFlagSaturation | kImgsFlagTint));
}

TEST_CASE(image_space_constructs_through_the_factory)
{
    register_image_space_form();

    // The reference's own sizeof assertion for type 83.
    const auto* entry = reference_form_type(83);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0xb0u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryImageSpace"));
    put_tag(payload, "DNAM", dnam());

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(83, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 83u);

    auto* imgs = static_cast<TESImageSpace*>(form);
    CHECK_EQ(imgs->editor_id(), std::string("FactoryImageSpace"));
    CHECK_EQ(imgs->data().eyeAdaptSpeed, 0.5f);
    CHECK_EQ(imgs->data().blurRadius, 7.0f);
    CHECK_EQ(imgs->data().sunlightDimmer, 0.65f);
    CHECK_EQ(imgs->data().bloomAlphaMultExterior, 0.7f);
    CHECK_EQ(imgs->data().getHitDampingConstant, 7.5f);
    CHECK_EQ(imgs->data().nightEyeBrightness, 0.6f);
    CHECK_EQ(imgs->data().cinematicSaturation, 1.1f);
    CHECK_EQ(imgs->data().cinematicTintValue, 0.75f);

    // Registration is one per type.
    CHECK(!register_form_constructor(83, &construct_image_space_record));
    form->~FormBase();
}

TEST_CASE(image_space_factory_refuses_a_malformed_record)
{
    register_image_space_form();
    // A declared chunk whose payload is missing is a malformed subrecord walk, not a default.
    const std::uint8_t truncated[] = {'D', 'N', 'A', 'M', 0x98, 0x00, 0x01};
    const char* error = nullptr;
    alignas(FormBase) unsigned char memory[512] = {};
    CHECK(construct_form(83, memory, truncated, sizeof truncated, &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
