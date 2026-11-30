#include "form_factory.hpp"
#include "tes_object_proj.hpp"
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
    put_u16(out, static_cast<std::uint16_t>(data.size()));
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

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> data;
    for (int value : {-10, -20, -30, 40, 50, 60})
        put_u16(data, static_cast<std::uint16_t>(static_cast<std::int16_t>(value)));
    return data;
}

void poke_u16(std::vector<std::uint8_t>& data, std::size_t offset, std::uint16_t value)
{
    data[offset] = static_cast<std::uint8_t>(value & 0xff);
    data[offset + 1] = static_cast<std::uint8_t>(value >> 8);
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

// The 0x54-byte Properties block. Offsets follow the reference ProjectileProperties and InitializeDefaults.
std::vector<std::uint8_t> proj_data()
{
    std::vector<std::uint8_t> data(BGSProjectile::kDataSize, 0);
    poke_u16(data, 0x00, 0x0b);          // flags
    poke_u16(data, 0x02, 4);             // type: Beam
    poke_float(data, 0x04, 0.25f);       // gravity
    poke_float(data, 0x08, 1800.5f);     // speed
    poke_float(data, 0x0c, 4096.0f);     // range
    poke_u32(data, 0x10, 0x01000001);    // light
    poke_u32(data, 0x14, 0x01000002);    // muzzle-flash light
    poke_float(data, 0x18, 0.125f);      // tracer chance
    poke_float(data, 0x1c, 12.5f);       // explosion alt-trigger proximity
    poke_float(data, 0x20, 3.5f);        // explosion alt-trigger timer
    poke_u32(data, 0x24, 0x01000003);    // explosion
    poke_u32(data, 0x28, 0x01000004);    // sound
    poke_float(data, 0x2c, 0.75f);       // muzzle-flash duration
    poke_float(data, 0x30, 2.25f);       // fade duration
    poke_float(data, 0x34, 55.5f);       // impact force
    poke_u32(data, 0x38, 0x01000005);    // countdown sound
    poke_u32(data, 0x3c, 0x01000006);    // disable sound
    poke_u32(data, 0x40, 0x01000007);    // default weapon source
    poke_float(data, 0x44, 1.5f);        // rotation X
    poke_float(data, 0x48, -2.5f);       // rotation Y
    poke_float(data, 0x4c, 0.5f);        // rotation Z
    poke_float(data, 0x50, 0.9f);        // bouncy mult
    return data;
}
} // namespace

TEST_CASE(decode_proj_reads_the_data_layout)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyMissile"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "FULL", text("Test Missile"));
    put_tag(payload, "MODL", text("projectiles\\missile.nif"));
    put_tag(payload, "DATA", proj_data());
    put_tag(payload, "VNAM", form_id(2));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{1, 2, 3});

    const auto fields = decode_proj(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyMissile"));
    CHECK_EQ(fields.fullName, std::string("Test Missile"));
    CHECK_EQ(fields.model, std::string("projectiles\\missile.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -10);
    CHECK_EQ(fields.bounds.max[2], 60);

    CHECK_EQ(fields.flags, 0x0bu);
    CHECK_EQ(fields.type, 4u);
    CHECK_EQ(fields.gravity, 0.25f);
    CHECK_EQ(fields.speed, 1800.5f);
    CHECK_EQ(fields.range, 4096.0f);
    CHECK_EQ(fields.light, 0x01000001u);
    CHECK_EQ(fields.muzzleFlashLight, 0x01000002u);
    CHECK_EQ(fields.tracerChance, 0.125f);
    CHECK_EQ(fields.explosionAltTriggerProximity, 12.5f);
    CHECK_EQ(fields.explosionAltTriggerTimer, 3.5f);
    CHECK_EQ(fields.explosion, 0x01000003u);
    CHECK_EQ(fields.sound, 0x01000004u);
    CHECK_EQ(fields.muzzleFlashDuration, 0.75f);
    CHECK_EQ(fields.fadeDuration, 2.25f);
    CHECK_EQ(fields.impactForce, 55.5f);
    CHECK_EQ(fields.countdownSound, 0x01000005u);
    CHECK_EQ(fields.disableSound, 0x01000006u);
    CHECK_EQ(fields.defaultWeaponSource, 0x01000007u);
    CHECK_EQ(fields.rotationX, 1.5f);
    CHECK_EQ(fields.rotationY, -2.5f);
    CHECK_EQ(fields.rotationZ, 0.5f);
    CHECK_EQ(fields.bouncyMult, 0.9f);
    CHECK_EQ(fields.soundLevel, 2u);
}

TEST_CASE(decode_proj_defaults_when_data_is_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_proj(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.type, 1u);
    CHECK_EQ(fields.gravity, 0.0f);
    CHECK_EQ(fields.speed, 1000.0f);
    CHECK_EQ(fields.range, 10000.0f);
    CHECK_EQ(fields.light, 0u);
    CHECK_EQ(fields.muzzleFlashLight, 0u);
    CHECK_EQ(fields.explosion, 0u);
    CHECK_EQ(fields.sound, 0u);
    CHECK_EQ(fields.fadeDuration, 0.5f);
    CHECK_EQ(fields.impactForce, 0.0f);
    CHECK_EQ(fields.countdownSound, 0u);
    CHECK_EQ(fields.disableSound, 0u);
    CHECK_EQ(fields.defaultWeaponSource, 0u);
    CHECK_EQ(fields.bouncyMult, 1.0f);
    CHECK_EQ(fields.soundLevel, 1u);
}

TEST_CASE(decode_proj_zero_fills_a_short_data_and_rejects_framing_errors)
{
    {
        // A short DATA chunk keeps the InitializeDefaults values it does not overwrite.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", std::vector<std::uint8_t>(8, 0));
        const auto fields = decode_proj(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.flags, 0u);
        CHECK_EQ(fields.speed, 1000.0f);
        CHECK_EQ(fields.range, 10000.0f);
        CHECK_EQ(fields.fadeDuration, 0.5f);
        CHECK_EQ(fields.bouncyMult, 1.0f);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>{1, 2, 3, 4});
        const auto fields = decode_proj(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "VNAM", std::vector<std::uint8_t>{1, 2});
        const auto fields = decode_proj(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(proj_constructs_through_the_factory)
{
    register_proj_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Lobber"));
    put_tag(payload, "MODL", text("projectiles\\grenade.nif"));
    put_tag(payload, "DATA", proj_data());

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(51, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 51u);

    auto* proj = static_cast<BGSProjectile*>(form);
    CHECK_EQ(proj->editor_id(), std::string("Lobber"));
    CHECK_EQ(proj->model(), std::string("projectiles\\grenade.nif"));
    CHECK_EQ(proj->type(), 4u);
    CHECK_EQ(proj->speed(), 1800.5f);
    CHECK_EQ(proj->gravity(), 0.25f);
    CHECK_EQ(proj->impact_force(), 55.5f);
    CHECK_EQ(proj->explosion(), 0x01000003u);
    CHECK_EQ(proj->muzzle_flash_light(), 0x01000002u);
    proj->~BGSProjectile();
}
