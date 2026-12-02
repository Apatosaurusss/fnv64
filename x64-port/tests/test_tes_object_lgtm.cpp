#include "form_factory.hpp"
#include "tes_object_lgtm.hpp"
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

// InteriorData as the reference lays it out: the three colours, fog near/far, the two
// directional rotations, directional fade, fog clip, fog power and the opaque trailing word.
std::vector<std::uint8_t> lgtm_data(std::uint32_t ambient, std::uint32_t directional, std::uint32_t fog,
                                    float fogNear, float fogFar, std::uint32_t rotationXY,
                                    std::uint32_t rotationZ, float directionalFade, float fogClip,
                                    float fogPower, std::uint32_t trailing)
{
    std::vector<std::uint8_t> data;
    put_u32(data, ambient);
    put_u32(data, directional);
    put_u32(data, fog);
    put_f32(data, fogNear);
    put_f32(data, fogFar);
    put_u32(data, rotationXY);
    put_u32(data, rotationZ);
    put_f32(data, directionalFade);
    put_f32(data, fogClip);
    put_f32(data, fogPower);
    put_u32(data, trailing);
    return data;
}
} // namespace

TEST_CASE(decode_lgtm_reads_every_data_field)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("DefaultLighting"));
    put_tag(payload, "DATA", lgtm_data(0x11223344, 0x55667788, 0x99aabbcc, 1.5f, 250.25f, 0x00000123,
                                       0x00000456, 0.75f, 4096.0f, 2.5f, 0xdeadbeef));

    const auto fields = decode_lgtm(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("DefaultLighting"));

    CHECK_EQ(fields.data.ambientColor, 0x11223344u);
    CHECK_EQ(fields.data.directionalColor, 0x55667788u);
    CHECK_EQ(fields.data.fogColor, 0x99aabbccu);
    CHECK(std::fabs(fields.data.fogNear - 1.5f) < 1e-6f);
    CHECK(std::fabs(fields.data.fogFar - 250.25f) < 1e-6f);
    CHECK_EQ(fields.data.directionalRotationXY, 0x123u);
    CHECK_EQ(fields.data.directionalRotationZ, 0x456u);
    CHECK(std::fabs(fields.data.directionalFade - 0.75f) < 1e-6f);
    CHECK(std::fabs(fields.data.fogClipDistance - 4096.0f) < 1e-6f);
    CHECK(std::fabs(fields.data.fogPower - 2.5f) < 1e-6f);
    CHECK_EQ(fields.data.trailingValue, 0xdeadbeefu);

    // The wire block is exactly InteriorData, 0x2c bytes.
    CHECK_EQ(sizeof(LgtmData), 44u);
}

TEST_CASE(decode_lgtm_defaults_follow_reset_form_data)
{
    // BGSLightingTemplate::ResetFormData (0x00526710) memsets Data, so even the 1.0 values that
    // InteriorData's constructor installs are zero on a form that has no DATA chunk.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NoData"));

    const auto fields = decode_lgtm(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("NoData"));
    CHECK_EQ(fields.data.ambientColor, 0u);
    CHECK_EQ(fields.data.directionalColor, 0u);
    CHECK_EQ(fields.data.fogColor, 0u);
    CHECK_EQ(fields.data.fogNear, 0.0f);
    CHECK_EQ(fields.data.fogFar, 0.0f);
    CHECK_EQ(fields.data.directionalRotationXY, 0u);
    CHECK_EQ(fields.data.directionalRotationZ, 0u);
    CHECK_EQ(fields.data.directionalFade, 0.0f);
    CHECK_EQ(fields.data.fogClipDistance, 0.0f);
    CHECK_EQ(fields.data.fogPower, 0.0f);
    CHECK_EQ(fields.data.trailingValue, 0u);

    BGSLightingTemplate fresh;
    CHECK_EQ(fresh.form_type(), 101u);
    CHECK(fresh.editor_id().empty());
    CHECK_EQ(fresh.data().fogNear, 0.0f);
    CHECK_EQ(fresh.data().directionalFade, 0.0f);
    CHECK_EQ(fresh.data().fogPower, 0.0f);
}

TEST_CASE(decode_lgtm_zero_fills_short_data)
{
    // One byte short of the 44-byte InteriorData block: GetChunkData zero-fills the destination, so only the
    // bytes actually present decode and the rest stay zero.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(8, 0x11));

    const auto fields = decode_lgtm(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.ambientColor, 0x11111111u);
    CHECK_EQ(fields.data.directionalColor, 0x11111111u);
    CHECK_EQ(fields.data.fogColor, 0u);
    CHECK_EQ(fields.data.fogNear, 0.0f);
    CHECK_EQ(fields.data.fogPower, 0.0f);
    CHECK_EQ(fields.data.trailingValue, 0u);
}

TEST_CASE(decode_lgtm_ignores_unknown_tags_and_reads_past_them)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    std::vector<std::uint8_t> obnd(12, 0);   // TESForm::readOBNDSubRecord, no BGSLightingTemplate member
    put_tag(payload, "OBND", obnd);
    put_tag(payload, "EDID", text("PastUnknown"));
    put_tag(payload, "DATA", lgtm_data(1, 2, 3, 4.0f, 5.0f, 6, 7, 8.0f, 9.0f, 10.0f, 11));

    const auto fields = decode_lgtm(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("PastUnknown"));
    CHECK_EQ(fields.data.ambientColor, 1u);
    CHECK_EQ(fields.data.trailingValue, 11u);
    CHECK(std::fabs(fields.data.fogPower - 10.0f) < 1e-6f);
}

TEST_CASE(decode_lgtm_ignores_bytes_past_the_struct)
{
    // ReadTypedData copies at most sizeof(InteriorData); a longer chunk is accepted.
    auto data = lgtm_data(0x10, 0x20, 0x30, 1.0f, 2.0f, 3, 4, 0.5f, 6.0f, 7.0f, 0x40);
    data.push_back(0x5a);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", data);

    const auto fields = decode_lgtm(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.ambientColor, 0x10u);
    CHECK_EQ(fields.data.directionalRotationXY, 3u);
    CHECK_EQ(fields.data.trailingValue, 0x40u);
}

TEST_CASE(lgtm_constructs_through_the_factory)
{
    register_lgtm_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CaveLighting"));
    put_tag(payload, "DATA", lgtm_data(0x0a0b0c0d, 0x1a1b1c1d, 0x2a2b2c2d, 10.5f, 900.0f, 0x11111111,
                                       0x22222222, 0.8f, 2048.0f, 1.25f, 0x33333333));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(101, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 101u);

    auto* lgtm = static_cast<BGSLightingTemplate*>(form);
    CHECK_EQ(lgtm->editor_id(), std::string("CaveLighting"));
    CHECK_EQ(lgtm->data().ambientColor, 0x0a0b0c0du);
    CHECK_EQ(lgtm->data().directionalColor, 0x1a1b1c1du);
    CHECK_EQ(lgtm->data().fogColor, 0x2a2b2c2du);
    CHECK(std::fabs(lgtm->data().fogNear - 10.5f) < 1e-6f);
    CHECK(std::fabs(lgtm->data().fogFar - 900.0f) < 1e-6f);
    CHECK_EQ(lgtm->data().directionalRotationXY, 0x11111111u);
    CHECK_EQ(lgtm->data().directionalRotationZ, 0x22222222u);
    CHECK(std::fabs(lgtm->data().directionalFade - 0.8f) < 1e-6f);
    CHECK(std::fabs(lgtm->data().fogClipDistance - 2048.0f) < 1e-6f);
    CHECK(std::fabs(lgtm->data().fogPower - 1.25f) < 1e-6f);
    CHECK_EQ(lgtm->data().trailingValue, 0x33333333u);
    form->~FormBase();
}

TEST_CASE(lgtm_factory_refuses_a_malformed_record)
{
    register_lgtm_form();
    // A declared chunk whose payload is missing is a malformed subrecord walk, not a default.
    const std::uint8_t truncated[] = {'D', 'A', 'T', 'A', 0x2c, 0x00, 0x01};
    const char* error = nullptr;
    alignas(FormBase) unsigned char memory[512] = {};
    CHECK(construct_form(101, memory, truncated, sizeof truncated, &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
