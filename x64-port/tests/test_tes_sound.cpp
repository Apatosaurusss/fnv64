#include "form_factory.hpp"
#include "tes_sound.hpp"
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
    put_u16(out, static_cast<std::uint16_t>(value & 0xffff));
    put_u16(out, static_cast<std::uint16_t>(value >> 16));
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

// The SNDD prefix is 36 bytes (0x24): every field before frequencyVariance.
std::vector<std::uint8_t> sndd(std::uint8_t minAttenuation, std::uint8_t maxAttenuation,
                               std::int8_t frequencyAdjustment, std::uint8_t unused, std::uint32_t flags,
                               std::uint16_t staticAttenuation, std::uint16_t stopTime,
                               const std::vector<std::uint16_t>& curve, std::uint16_t reverb,
                               std::uint32_t priority, std::uint32_t unknown1c, std::uint32_t unknown20)
{
    std::vector<std::uint8_t> data;
    data.push_back(minAttenuation);
    data.push_back(maxAttenuation);
    data.push_back(static_cast<std::uint8_t>(frequencyAdjustment));
    data.push_back(unused);
    put_u32(data, flags);
    put_u16(data, staticAttenuation);
    put_u16(data, stopTime);
    for (const auto point : curve)
        put_u16(data, point);
    put_u16(data, reverb);
    put_u32(data, priority);
    put_u32(data, unknown1c);
    put_u32(data, unknown20);
    return data;
}
} // namespace

TEST_CASE(decode_sound_reads_edid_fnam_and_the_sndd_block)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MySound"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "FNAM", text("sound\\fx\\blip.wav"));
    put_tag(payload, "SNDD",
            sndd(10, 20, -5, 7, 0x00010203u, 0x1234, 0x5678, {1, 2, 3, 4, 5}, 0x0abc, 0x11223344u,
                 0x55667788u, 0x99aabbccu));
    put_tag(payload, "RNAM", std::vector<std::uint8_t>{0x7f});

    const auto fields = decode_sound(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MySound"));
    CHECK_EQ(fields.soundFile, std::string("sound\\fx\\blip.wav"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.max[2], 30);

    const auto& data = fields.data;
    CHECK_EQ(data.minAttenuation, 10u);
    CHECK_EQ(data.maxAttenuation, 20u);
    CHECK_EQ(data.frequencyAdjustment, -5);
    CHECK_EQ(data.unused, 7u);
    CHECK_EQ(data.soundFlags, 0x00010203u);
    CHECK_EQ(data.staticAttenuation, 0x1234u);
    CHECK_EQ(data.stopTime, 0x5678u);
    CHECK_EQ(data.attenuationCurve[0], 1u);
    CHECK_EQ(data.attenuationCurve[4], 5u);
    CHECK_EQ(data.reverbAttenuation, 0x0abcu);
    CHECK_EQ(data.priority, 0x11223344u);
    CHECK_EQ(data.unknown1c, 0x55667788u);
    CHECK_EQ(data.unknown20, 0x99aabbccu);
    // RNAM writes the trailing byte, the same byte frequencyVariance occupies.
    CHECK_EQ(data.frequencyVariance, 0x7f);
}

TEST_CASE(decode_sound_leaves_reset_form_data_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(3, 0xaa));

    const auto fields = decode_sound(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.soundFile.empty());
    CHECK(!fields.bounds.present);

    // TESSound::ResetFormData (0x005e2ef0) is what a fresh form holds.
    const auto& data = fields.data;
    CHECK_EQ(data.minAttenuation, 0u);
    CHECK_EQ(data.maxAttenuation, 0u);
    CHECK_EQ(data.frequencyAdjustment, 0);
    CHECK_EQ(data.unused, 0u);
    CHECK_EQ(data.soundFlags, 0u);
    CHECK_EQ(data.staticAttenuation, 0u);
    CHECK_EQ(data.stopTime, 0u);
    CHECK_EQ(data.attenuationCurve[0], 100u);
    CHECK_EQ(data.attenuationCurve[1], 50u);
    CHECK_EQ(data.attenuationCurve[2], 20u);
    CHECK_EQ(data.attenuationCurve[3], 5u);
    CHECK_EQ(data.attenuationCurve[4], 0u);
    CHECK_EQ(data.reverbAttenuation, 80u);
    CHECK_EQ(data.priority, 128u);
    CHECK_EQ(data.unknown1c, 0u);
    CHECK_EQ(data.unknown20, 0u);
    CHECK_EQ(data.frequencyVariance, 0);
}

TEST_CASE(decode_sound_maps_the_legacy_sndx_header)
{
    // SNDX: min, max, pitch, unused, flags, frequency, attenuation bytes. Load copies frequency into
    // staticAttenuation and the "attenuation bytes" word into stopTime; m_ucUnused is dropped.
    std::vector<std::uint8_t> sndx{5, 9, 0xf6, 0x7f};
    put_u32(sndx, 0x00000011u);
    put_u16(sndx, 0x2020);
    put_u16(sndx, 0x3030);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "SNDX", sndx);

    const auto fields = decode_sound(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.minAttenuation, 5u);
    CHECK_EQ(fields.data.maxAttenuation, 9u);
    CHECK_EQ(fields.data.frequencyAdjustment, -10);
    CHECK_EQ(fields.data.unused, 0u);   // not taken from SNDX
    CHECK_EQ(fields.data.soundFlags, 0x11u);
    CHECK_EQ(fields.data.staticAttenuation, 0x2020u);
    CHECK_EQ(fields.data.stopTime, 0x3030u);
    CHECK_EQ(fields.data.attenuationCurve[0], 100u);   // SNDX does not touch the curve
    CHECK_EQ(fields.data.priority, 128u);
}

TEST_CASE(decode_sound_rewrites_the_old_linear_anam_curve)
{
    std::vector<std::uint8_t> legacy;
    for (const auto point : {100, 75, 50, 25, 0})
        put_u16(legacy, static_cast<std::uint16_t>(point));

    std::vector<std::uint8_t> payload;
    put_tag(payload, "ANAM", legacy);

    const auto fields = decode_sound(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.attenuationCurve[0], 100u);
    CHECK_EQ(fields.data.attenuationCurve[1], 50u);
    CHECK_EQ(fields.data.attenuationCurve[2], 20u);
    CHECK_EQ(fields.data.attenuationCurve[3], 5u);
    CHECK_EQ(fields.data.attenuationCurve[4], 0u);

    // A curve that is not the old linear set is kept as written.
    std::vector<std::uint8_t> custom;
    for (const auto point : {1, 2, 3, 4, 5})
        put_u16(custom, static_cast<std::uint16_t>(point));
    std::vector<std::uint8_t> other;
    put_tag(other, "ANAM", custom);
    const auto kept = decode_sound(other.data(), other.size());
    CHECK_EQ(kept.data.attenuationCurve[0], 1u);
    CHECK_EQ(kept.data.attenuationCurve[4], 5u);
}

TEST_CASE(decode_sound_reads_gnam_hnam_and_rnam)
{
    std::vector<std::uint8_t> payload;
    std::vector<std::uint8_t> gnam;
    put_u16(gnam, 0x0abc);
    put_tag(payload, "GNAM", gnam);
    std::vector<std::uint8_t> hnam;
    put_u32(hnam, 0x0000beefu);
    put_tag(payload, "HNAM", hnam);
    put_tag(payload, "RNAM", std::vector<std::uint8_t>{0xff});

    const auto fields = decode_sound(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.reverbAttenuation, 0x0abcu);
    CHECK_EQ(fields.data.priority, 0xbeefu);
    CHECK_EQ(fields.data.frequencyVariance, -1);
}

TEST_CASE(decode_sound_rejects_short_fixed_size_payloads)
{
    for (const char* tag : {"SNDD", "SNDX", "GNAM", "HNAM"})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, tag, std::vector<std::uint8_t>(1, 0));
        const auto fields = decode_sound(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(tag) != std::string::npos);
    }

    // 35 bytes cannot fill the 36-byte SNDD prefix.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SNDD", std::vector<std::uint8_t>(35, 0));
    const auto fields = decode_sound(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("SNDD") != std::string::npos);
}

TEST_CASE(decode_sound_skips_unknown_tags_and_keeps_decoding)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("not-a-model"));
    put_tag(payload, "FNAM", text("sound\\keep.wav"));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0x5a));
    std::vector<std::uint8_t> rnam{0x01};
    put_tag(payload, "RNAM", rnam);

    const auto fields = decode_sound(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.soundFile, std::string("sound\\keep.wav"));
    CHECK_EQ(fields.data.frequencyVariance, 1);
}

TEST_CASE(sound_constructs_through_the_factory)
{
    register_sound_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CrateSound"));
    put_tag(payload, "FNAM", text("sound\\clutter\\crate.wav"));
    put_tag(payload, "SNDD",
            sndd(2, 40, 0, 0, 0x21u, 0x1111, 0x2222, {100, 50, 20, 5, 0}, 90, 0x40, 0, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(13, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 13u);

    auto* sound = static_cast<TESSound*>(form);
    CHECK_EQ(sound->editor_id(), std::string("CrateSound"));
    CHECK_EQ(sound->sound_file(), std::string("sound\\clutter\\crate.wav"));
    CHECK_EQ(sound->data().minAttenuation, 2u);
    CHECK_EQ(sound->data().maxAttenuation, 40u);
    CHECK_EQ(sound->data().soundFlags, 0x21u);
    CHECK_EQ(sound->data().staticAttenuation, 0x1111u);
    CHECK_EQ(sound->data().stopTime, 0x2222u);
    CHECK_EQ(sound->data().reverbAttenuation, 90u);
    CHECK_EQ(sound->data().priority, 0x40u);
    form->~FormBase();
}

TEST_CASE(sound_factory_refuses_a_malformed_record)
{
    register_sound_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SNDD", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(13, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
