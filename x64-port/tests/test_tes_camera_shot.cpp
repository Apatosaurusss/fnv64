#include "form_factory.hpp"
#include "tes_camera_shot.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
}

void put_float(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32(out, bits);
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    out.push_back(static_cast<std::uint8_t>(data.size() & 0xff));
    out.push_back(static_cast<std::uint8_t>(data.size() >> 8));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

std::vector<std::uint8_t> form_id(std::uint32_t id)
{
    std::vector<std::uint8_t> data;
    put_u32(data, id);
    return data;
}

void poke_u32(std::vector<std::uint8_t>& data, std::size_t offset, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        data[offset + i] = static_cast<std::uint8_t>((value >> (8 * i)) & 0xff);
}

void poke_float(std::vector<std::uint8_t>& data, std::size_t offset, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    poke_u32(data, offset, bits);
}

// The 0x28-byte CAMERA_SHOT_DATA block. Offsets follow BGSCameraShot__CAMERA_SHOT_DATA.
std::vector<std::uint8_t> camera_shot_data()
{
    std::vector<std::uint8_t> data(BGSCameraShot::kDataSize, 0);
    poke_u32(data, 0x00, 1);             // action: CA_FLY
    poke_u32(data, 0x04, 1);             // input object: CO_PROJECTILE
    poke_u32(data, 0x08, 2);             // attacker: CO_TARGET
    poke_u32(data, 0x0c, 0x15);          // flags
    poke_float(data, 0x10, 1.25f);       // min time
    poke_float(data, 0x14, 0.75f);       // target percent
    poke_float(data, 0x18, 2.5f);        // time multiplier
    poke_float(data, 0x1c, 9.5f);        // max time
    poke_float(data, 0x20, 3.5f);        // camera value 1
    poke_float(data, 0x24, -1.5f);       // camera value 2
    return data;
}

// The pre-retail 0x20-byte OLD_CAMERA_SHOT_DATA block, laid out as the reference CameraShotLegacyData.
std::vector<std::uint8_t> legacy_camera_shot_data()
{
    std::vector<std::uint8_t> data(BGSCameraShot::kLegacyDataSize, 0);
    poke_u32(data, 0x00, 0);             // action
    poke_u32(data, 0x04, 1);             // location
    poke_u32(data, 0x08, 2);             // target
    poke_u32(data, 0x0c, 0x0d);          // flags
    poke_float(data, 0x10, 0.5f);        // player mult -> min time
    poke_float(data, 0x14, 4.0f);        // global mult -> time multiplier
    poke_float(data, 0x18, 6.0f);        // max time
    poke_float(data, 0x1c, 2.25f);       // min time -> camera value 1
    return data;
}
} // namespace

TEST_CASE(decode_camera_shot_reads_the_data_layout)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VATSHitCam"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0x7f));    // validated, then dropped
    put_tag(payload, "MODL", text("cameras\\vats\\hit.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x01));   // texture list, not the path
    put_tag(payload, "MNAM", form_id(0x000a0b0c));
    put_tag(payload, "DATA", camera_shot_data());
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{1, 2, 3});

    const auto fields = decode_camera_shot(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("VATSHitCam"));
    CHECK_EQ(fields.model, std::string("cameras\\vats\\hit.nif"));
    CHECK_EQ(fields.imageSpaceModifier, 0x000a0b0cu);

    CHECK_EQ(fields.action, 1u);
    CHECK_EQ(fields.inputObject, 1u);
    CHECK_EQ(fields.attacker, 2u);
    CHECK_EQ(fields.flags, 0x15u);
    CHECK_EQ(fields.minTime, 1.25f);
    CHECK_EQ(fields.targetPercent, 0.75f);
    CHECK_EQ(fields.timeMultiplier, 2.5f);
    CHECK_EQ(fields.maxTime, 9.5f);
    CHECK_EQ(fields.cameraValue1, 3.5f);
    CHECK_EQ(fields.cameraValue2, -1.5f);
}

TEST_CASE(decode_camera_shot_keeps_the_reset_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_camera_shot(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.imageSpaceModifier, 0u);

    // ResetFormData (0x0058bf50).
    CHECK_EQ(fields.action, 2u);             // CAM_ACTION_CA_HIT
    CHECK_EQ(fields.inputObject, 2u);        // CAM_OBJECT_CO_TARGET
    CHECK_EQ(fields.attacker, 0u);           // CAM_OBJECT_CO_ATTACKER
    CHECK_EQ(fields.flags, 3u);
    CHECK_EQ(fields.minTime, 0.0f);
    CHECK_EQ(fields.targetPercent, 0.0f);
    CHECK_EQ(fields.timeMultiplier, 1.0f);
    CHECK_EQ(fields.maxTime, 0.0f);
    CHECK_EQ(fields.cameraValue1, 0.0f);
    CHECK_EQ(fields.cameraValue2, 0.0f);
}

TEST_CASE(decode_camera_shot_zero_fills_a_short_data_block)
{
    // Load memsets 0x28 bytes first, so the fields a short chunk does not cover are zero, not ResetFormData defaults.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{7, 0, 0, 0});

    const auto fields = decode_camera_shot(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.action, 7u);
    CHECK_EQ(fields.inputObject, 0u);
    CHECK_EQ(fields.attacker, 0u);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.timeMultiplier, 0.0f);
    CHECK_EQ(fields.cameraValue2, 0.0f);
}

TEST_CASE(decode_camera_shot_zero_fills_a_short_mnam)
{
    // Load zero-initializes the destination dword, so a short chunk keeps the bytes it does cover and zero otherwise.
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "MNAM", std::vector<std::uint8_t>{0x01, 0x02});
        const auto fields = decode_camera_shot(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.imageSpaceModifier, 0x00000201u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "MNAM", std::vector<std::uint8_t>{});
        const auto fields = decode_camera_shot(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.imageSpaceModifier, 0u);
    }
}

TEST_CASE(decode_camera_shot_reads_the_legacy_32_byte_data_layout)
{
    // Load branches on the chunk size being exactly 32 and copies eight CameraShotLegacyData fields. targetPercent and
    // cameraValue2 are not among them, so they keep the ResetFormData zeros.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", legacy_camera_shot_data());

    const auto fields = decode_camera_shot(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.action, 0u);
    CHECK_EQ(fields.inputObject, 1u);
    CHECK_EQ(fields.attacker, 2u);
    CHECK_EQ(fields.flags, 0x0du);
    CHECK_EQ(fields.minTime, 0.5f);
    CHECK_EQ(fields.timeMultiplier, 4.0f);
    // 0x18/0x1c hold max time and min time in the legacy block; the new layout would read 2.25f as max time.
    CHECK_EQ(fields.maxTime, 6.0f);
    CHECK_EQ(fields.cameraValue1, 2.25f);
    CHECK_EQ(fields.targetPercent, 0.0f);
    CHECK_EQ(fields.cameraValue2, 0.0f);
}

TEST_CASE(decode_camera_shot_rejects_short_bound_data_and_broken_framing)
{
    {
        // readOBNDSubRecord reads both 6-byte corners; 8 bytes cannot satisfy it.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "EDID", text("ShortOBND"));
        put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0x01));
        const auto fields = decode_camera_shot(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("OBND") != std::string::npos);
    }
    {
        // A subrecord header that stops after the tag cannot be framed.
        std::vector<std::uint8_t> payload{'E', 'D', 'I', 'D', 0x01};
        const auto fields = decode_camera_shot(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        // A declared size that runs past the payload cannot be framed.
        std::vector<std::uint8_t> payload{'E', 'D', 'I', 'D', 0x40, 0x00, 'A'};
        const auto fields = decode_camera_shot(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(camera_shot_constructs_through_the_factory)
{
    register_camera_shot_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryCam"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    put_tag(payload, "MODL", text("cameras\\vats\\factory.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x02));   // must not replace the MODL path
    put_tag(payload, "MNAM", form_id(0x00010203));
    put_tag(payload, "DATA", camera_shot_data());

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(91, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 91u);

    auto* shot = static_cast<BGSCameraShot*>(form);
    CHECK_EQ(shot->editor_id(), std::string("FactoryCam"));
    CHECK_EQ(shot->model(), std::string("cameras\\vats\\factory.nif"));
    CHECK_EQ(shot->image_space_modifier(), 0x00010203u);
    CHECK_EQ(shot->action(), 1u);
    CHECK_EQ(shot->flags(), 0x15u);
    CHECK_EQ(shot->time_multiplier(), 2.5f);
    CHECK_EQ(shot->camera_value2(), -1.5f);
    shot->~BGSCameraShot();
}
