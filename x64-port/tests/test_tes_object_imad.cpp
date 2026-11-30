#include "form_factory.hpp"
#include "tes_object_imad.hpp"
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

std::vector<std::uint8_t> form_id(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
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

// The 244-byte DNAM block, written field by field at the reference offsets.
std::vector<std::uint8_t> dnam()
{
    std::vector<std::uint8_t> data(ImadData::kSize, 0);

    // ResetFormData gives every channel two keys; keep that baseline and override the interesting ones.
    for (std::size_t channel = 0; channel < 21; ++channel)
    {
        set_u32(data, 0x008 + channel * 8, 2);
        set_u32(data, 0x008 + channel * 8 + 4, 2);
    }

    set_u32(data, 0x000, 1);           // flags: Animatable (reference m_bOverride)
    set_f32(data, 0x004, 3.5f);        // duration

    // parameterKeyCounts: eye adapt, bloom blur radius, bloom threshold, bloom scale, saturation, brightness,
    // contrast.
    set_u32(data, 0x008 + 0 * 8, 3);
    set_u32(data, 0x008 + 0 * 8 + 4, 4);
    set_u32(data, 0x008 + 1 * 8, 5);
    set_u32(data, 0x008 + 1 * 8 + 4, 6);
    set_u32(data, 0x008 + 2 * 8, 7);
    set_u32(data, 0x008 + 2 * 8 + 4, 8);
    set_u32(data, 0x008 + 3 * 8, 9);
    set_u32(data, 0x008 + 3 * 8 + 4, 10);
    set_u32(data, 0x008 + 17 * 8, 11);
    set_u32(data, 0x008 + 17 * 8 + 4, 12);
    set_u32(data, 0x008 + 18 * 8, 13);
    set_u32(data, 0x008 + 18 * 8 + 4, 14);
    set_u32(data, 0x008 + 19 * 8, 15);
    set_u32(data, 0x008 + 19 * 8 + 4, 16);

    set_u32(data, 0x0b0, 21);          // tint colour keys
    set_u32(data, 0x0b4, 22);          // blur radius keys
    set_u32(data, 0x0b8, 23);          // double vision keys
    set_u32(data, 0x0bc, 24);          // radial blur strength keys
    set_u32(data, 0x0c0, 25);          // radial blur ramp up keys
    set_u32(data, 0x0c4, 26);          // radial blur start keys
    set_u32(data, 0x0c8, 1);           // radial blur use target
    set_f32(data, 0x0cc, 0.25f);       // radial blur centre X
    set_f32(data, 0x0d0, 0.75f);       // radial blur centre Y
    set_u32(data, 0x0d4, 27);          // depth of field strength keys
    set_u32(data, 0x0d8, 28);          // depth of field distance keys
    set_u32(data, 0x0dc, 29);          // depth of field range keys
    data[0x0e0] = 1;                   // depth of field use target
    data[0x0e1] = 0x05;                // depth of field flags: Mode - Front | No Sky
    data[0x0e2] = 0xaa;                // unused
    data[0x0e3] = 0xbb;
    set_u32(data, 0x0e4, 30);          // radial blur ramp down keys
    set_u32(data, 0x0e8, 31);          // radial blur down start keys
    set_u32(data, 0x0ec, 32);          // fade colour keys
    set_u32(data, 0x0f0, 33);          // motion blur strength keys
    return data;
}
} // namespace

TEST_CASE(decode_imad_reads_the_dnam_block_and_links)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyImageMod"));
    put_tag(payload, "FULL", text("Blurry"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));   // kept by TESForm; not this data class
    put_tag(payload, "BNAM", std::vector<std::uint8_t>(16, 0x5a)); // key list payload, count still comes from DNAM
    put_tag(payload, "DNAM", dnam());
    put_tag(payload, "RDSD", form_id(0x00012345));
    put_tag(payload, "RDSI", form_id(0x00012346));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));  // unknown tags are skipped

    const auto fields = decode_imad(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyImageMod"));
    CHECK_EQ(fields.fullName, std::string("Blurry"));
    CHECK(fields.hasData);

    CHECK_EQ(fields.data.flags, 1u);
    CHECK_EQ(fields.data.duration, 3.5f);

    CHECK_EQ(fields.data.parameterKeyCounts[kImadHdrEyeAdaptSpeed][0], 3u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadHdrEyeAdaptSpeed][1], 4u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadHdrBloomBlurRadius][0], 5u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadHdrBloomBlurRadius][1], 6u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadHdrBloomThreshold][0], 7u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadHdrBloomThreshold][1], 8u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadHdrBloomScale][0], 9u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadHdrBloomScale][1], 10u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadCinematicSaturation][0], 11u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadCinematicSaturation][1], 12u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadCinematicBrightness][0], 13u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadCinematicBrightness][1], 14u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadCinematicContrast][0], 15u);
    CHECK_EQ(fields.data.parameterKeyCounts[kImadCinematicContrast][1], 16u);
    CHECK_EQ(fields.data.parameterKeyCounts[20][0], 2u);

    CHECK_EQ(fields.data.tintColorKeys, 21u);
    CHECK_EQ(fields.data.blurRadiusKeys, 22u);
    CHECK_EQ(fields.data.doubleVisionKeys, 23u);
    CHECK_EQ(fields.data.radialBlurStrengthKeys, 24u);
    CHECK_EQ(fields.data.radialBlurRampUpKeys, 25u);
    CHECK_EQ(fields.data.radialBlurStartKeys, 26u);
    CHECK_EQ(fields.data.radialBlurUseTarget, 1u);
    CHECK_EQ(fields.data.radialBlurCenterX, 0.25f);
    CHECK_EQ(fields.data.radialBlurCenterY, 0.75f);
    CHECK_EQ(fields.data.depthOfFieldStrengthKeys, 27u);
    CHECK_EQ(fields.data.depthOfFieldDistanceKeys, 28u);
    CHECK_EQ(fields.data.depthOfFieldRangeKeys, 29u);
    CHECK_EQ(fields.data.depthOfFieldUseTarget, 1u);
    CHECK_EQ(fields.data.depthOfFieldFlags, 0x05u);
    CHECK_EQ(fields.data.unused[0], 0xaa);
    CHECK_EQ(fields.data.unused[1], 0xbb);
    CHECK_EQ(fields.data.radialBlurRampDownKeys, 30u);
    CHECK_EQ(fields.data.radialBlurDownStartKeys, 31u);
    CHECK_EQ(fields.data.fadeColorKeys, 32u);
    CHECK_EQ(fields.data.motionBlurStrengthKeys, 33u);

    CHECK_EQ(fields.introSound, 0x00012345u);
    CHECK_EQ(fields.outroSound, 0x00012346u);
}

TEST_CASE(decode_imad_keeps_the_reset_defaults_without_dnam)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_imad(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.fullName.empty());
    CHECK(!fields.hasData);

    CHECK_EQ(fields.data.flags, 0u);
    CHECK_EQ(fields.data.duration, 1.0f);
    CHECK_EQ(fields.data.parameterKeyCounts[0][0], 2u);
    CHECK_EQ(fields.data.parameterKeyCounts[0][1], 2u);
    CHECK_EQ(fields.data.parameterKeyCounts[20][1], 2u);
    CHECK_EQ(fields.data.tintColorKeys, 2u);
    CHECK_EQ(fields.data.blurRadiusKeys, 2u);
    CHECK_EQ(fields.data.doubleVisionKeys, 2u);
    CHECK_EQ(fields.data.radialBlurStrengthKeys, 2u);
    CHECK_EQ(fields.data.radialBlurRampUpKeys, 2u);
    CHECK_EQ(fields.data.radialBlurStartKeys, 2u);
    CHECK_EQ(fields.data.radialBlurUseTarget, 0u);
    CHECK_EQ(fields.data.radialBlurCenterX, 0.5f);
    CHECK_EQ(fields.data.radialBlurCenterY, 0.5f);
    CHECK_EQ(fields.data.depthOfFieldStrengthKeys, 2u);
    CHECK_EQ(fields.data.depthOfFieldDistanceKeys, 2u);
    CHECK_EQ(fields.data.depthOfFieldRangeKeys, 2u);
    CHECK_EQ(fields.data.depthOfFieldUseTarget, 0u);
    CHECK_EQ(fields.data.depthOfFieldFlags, 0u);
    CHECK_EQ(fields.data.radialBlurRampDownKeys, 2u);
    CHECK_EQ(fields.data.radialBlurDownStartKeys, 2u);
    CHECK_EQ(fields.data.fadeColorKeys, 2u);
    CHECK_EQ(fields.data.motionBlurStrengthKeys, 2u);

    CHECK_EQ(fields.introSound, 0u);
    CHECK_EQ(fields.outroSound, 0u);
}

TEST_CASE(decode_imad_zero_fills_a_short_dnam_and_rejects_a_short_form_id)
{
    // DNAM is loaded as one 0xf4-byte struct; GetChunkData zero-fills it, so a short chunk decodes its leading
    // bytes and leaves the rest zero.
    std::vector<std::uint8_t> shortData;
    put_tag(shortData, "EDID", text("ShortData"));
    put_tag(shortData, "DNAM", std::vector<std::uint8_t>(8, 0));

    auto fields = decode_imad(shortData.data(), shortData.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.hasData, true);
    CHECK_EQ(fields.data.flags, 0u);
    CHECK_EQ(fields.data.duration, 0.0f);
    CHECK_EQ(fields.data.tintColorKeys, 0u);
    CHECK_EQ(fields.data.radialBlurCenterX, 0.0f);
    CHECK_EQ(fields.data.motionBlurStrengthKeys, 0u);

    // The two sound links are FormIDs, so a two-byte chunk is malformed.
    std::vector<std::uint8_t> shortSound;
    put_tag(shortSound, "RDSD", std::vector<std::uint8_t>{0x01, 0x02});
    fields = decode_imad(shortSound.data(), shortSound.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("RDSD") != std::string::npos);
}

TEST_CASE(imad_constructs_through_the_factory)
{
    register_imad_form();

    // The reference's own sizeof assertion for type 84.
    const auto* entry = reference_form_type(84);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x730u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryImageMod"));
    put_tag(payload, "FULL", text("Factory Blur"));
    put_tag(payload, "DNAM", dnam());
    put_tag(payload, "RDSD", form_id(0x000abcde));
    put_tag(payload, "RDSI", form_id(0x000abcdf));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(84, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 84u);

    auto* imad = static_cast<TESImageSpaceModifier*>(form);
    CHECK_EQ(imad->editor_id(), std::string("FactoryImageMod"));
    CHECK_EQ(imad->full_name(), std::string("Factory Blur"));
    CHECK(imad->has_data());
    CHECK_EQ(imad->data().duration, 3.5f);
    CHECK_EQ(imad->data().tintColorKeys, 21u);
    CHECK_EQ(imad->data().blurRadiusKeys, 22u);
    CHECK_EQ(imad->data().doubleVisionKeys, 23u);
    CHECK_EQ(imad->data().depthOfFieldStrengthKeys, 27u);
    CHECK_EQ(imad->data().depthOfFieldFlags, 0x05u);
    CHECK_EQ(imad->intro_sound(), 0x000abcdeu);
    CHECK_EQ(imad->outro_sound(), 0x000abcdfu);

    // Registration is one per type.
    CHECK(!register_form_constructor(84, &construct_imad_record));
    form->~FormBase();
}

TEST_CASE(imad_factory_refuses_a_malformed_record)
{
    register_imad_form();
    // A declared chunk whose payload is missing is a malformed subrecord walk, not a default.
    const std::uint8_t truncated[] = {'D', 'N', 'A', 'M', 0xf4, 0x00, 0x01};
    const char* error = nullptr;
    alignas(FormBase) unsigned char memory[1024] = {};
    CHECK(construct_form(84, memory, truncated, sizeof truncated, &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
