#include "form_factory.hpp"
#include "tes_object_ammo.hpp"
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
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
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

std::vector<std::uint8_t> id(std::uint32_t value)
{
    std::vector<std::uint8_t> bytes;
    put_u32(bytes, value);
    return bytes;
}

std::vector<std::uint8_t> ammo_data(float speed, std::uint8_t flags)
{
    std::vector<std::uint8_t> bytes;
    put_float(bytes, speed);
    bytes.push_back(flags);
    bytes.insert(bytes.end(), 3, 0);
    return bytes;
}

std::vector<std::uint8_t> projectile_data(std::uint8_t flags, std::uint32_t projectile, float speed,
                                          std::uint32_t shell, float damage)
{
    std::vector<std::uint8_t> bytes{flags, 0, 0, 0};
    put_u32(bytes, projectile);
    put_float(bytes, speed);
    put_u32(bytes, shell);
    put_float(bytes, damage);
    return bytes;
}
} // namespace

TEST_CASE(decode_ammo_reads_disk_blocks_and_preserves_reference_ids)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Ammo556"));
    put_tag(payload, "FULL", text("5.56mm Round"));
    put_tag(payload, "MODL", text("weapons\\ammo\\556.nif"));
    put_tag(payload, "ICON", text("interface\\icons\\ammo.dds"));
    put_tag(payload, "MICO", text("interface\\icons\\ammo_message.dds"));
    put_tag(payload, "SCRI", id(0x02000456));
    put_tag(payload, "YNAM", id(0x03000011));
    put_tag(payload, "ZNAM", id(0x03000022));
    put_tag(payload, "DATA", ammo_data(2750.0f, 0x05));
    put_tag(payload, "DAT2", projectile_data(0x03, 0x01001234, 1800.5f, 0x02005678, 1.25f));
    put_tag(payload, "ONAM", text("High velocity cartridge"));
    put_tag(payload, "QNAM", text("5.56"));
    put_tag(payload, "RLIC", id(0x04000001));
    put_tag(payload, "RLIC", id(0x04000002));

    const auto fields = decode_ammo(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Ammo556"));
    CHECK_EQ(fields.fullName, std::string("5.56mm Round"));
    CHECK_EQ(fields.model, std::string("weapons\\ammo\\556.nif"));
    CHECK_EQ(fields.icon, std::string("interface\\icons\\ammo.dds"));
    CHECK_EQ(fields.messageIcon, std::string("interface\\icons\\ammo_message.dds"));
    CHECK_EQ(fields.script, 0x02000456u);
    CHECK_EQ(fields.pickupSound, 0x03000011u);
    CHECK_EQ(fields.putdownSound, 0x03000022u);
    CHECK_EQ(fields.speed, 2750.0f);
    CHECK_EQ(fields.flags, 0x05u);
    CHECK_EQ(fields.projectileFlags, 0x03u);
    CHECK_EQ(fields.projectile, 0x01001234u);
    CHECK_EQ(fields.projectileSpeed, 1800.5f);
    CHECK_EQ(fields.shellCasing, 0x02005678u);
    CHECK_EQ(fields.damageMultiplier, 1.25f);
    CHECK_EQ(fields.description, std::string("High velocity cartridge"));
    CHECK_EQ(fields.abbreviation, std::string("5.56"));
    CHECK_EQ(fields.effects.size(), 2u);
    CHECK_EQ(fields.effects[0], 0x04000001u);
    CHECK_EQ(fields.effects[1], 0x04000002u);
}

TEST_CASE(decode_ammo_defaults_optional_fields_and_ignores_component_payloads)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0xaa));
    put_tag(payload, "MODD", {1});
    put_tag(payload, "DEST", {0, 0, 0, 0});

    const auto fields = decode_ammo(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.speed, 0.0f);
    CHECK_EQ(fields.projectile, 0u);
    CHECK(fields.effects.empty());
}

TEST_CASE(decode_ammo_rejects_short_obnd_and_form_ids)
{
    for (const auto* tag : {"OBND", "SCRI", "YNAM", "ZNAM", "RLIC"})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, tag, {});
        CHECK(!decode_ammo(payload.data(), payload.size()).error.empty());
    }
}

TEST_CASE(ammo_constructs_through_factory_without_pointer_casting_form_ids)
{
    register_ammo_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DAT2", projectile_data(1, 0x03001234, 1000.0f, 0x04005678, 2.0f));
    put_tag(payload, "RLIC", id(0x05000077));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    auto* form = construct_form(TESAmmo::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 41u);
    auto* ammo = static_cast<TESAmmo*>(form);
    CHECK_EQ(ammo->projectile(), 0x03001234u);
    CHECK_EQ(ammo->shell_casing(), 0x04005678u);
    CHECK_EQ(ammo->effects().size(), 1u);
    CHECK_EQ(ammo->effects()[0], 0x05000077u);
    form->~FormBase();
}

TEST_CASE(ammo_fixed_chunks_match_retail_zero_fill_and_truncation)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", ammo_data(12.5f, 0x5a));
    auto shortData = decode_ammo(payload.data(), payload.size());
    CHECK(shortData.error.empty());
    CHECK_EQ(shortData.speed, 12.5f);
    CHECK_EQ(shortData.flags, 0x5au);

    payload.clear();
    auto projectile = projectile_data(1, 0x03001234, 1000.0f, 0x04005678, 2.0f);
    projectile.resize(12); // Retail FalloutNV.esm uses 12-byte DAT2 chunks.
    put_tag(payload, "DAT2", projectile); // The remaining fields start at zero.
    auto shortProjectile = decode_ammo(payload.data(), payload.size());
    CHECK(shortProjectile.error.empty());
    CHECK_EQ(shortProjectile.projectile, 0x03001234u);
    CHECK_EQ(shortProjectile.projectileSpeed, 1000.0f);
    CHECK_EQ(shortProjectile.shellCasing, 0u);
    CHECK_EQ(shortProjectile.damageMultiplier, 0.0f);

    payload.clear();
    put_tag(payload, "DAT2", std::vector<std::uint8_t>(26, 0x7f));
    auto longProjectile = decode_ammo(payload.data(), payload.size());
    CHECK(longProjectile.error.empty());
    CHECK_EQ(longProjectile.projectileFlags, 0x7fu);
    CHECK_EQ(longProjectile.shellCasing, 0x7f7f7f7fu);
    std::uint32_t expectedDamageBits = 0x007f7f7fu; // GetChunkData copies N-1 bytes and zeroes the final byte.
    float expectedDamage = 0.0f;
    std::memcpy(&expectedDamage, &expectedDamageBits, sizeof(expectedDamage));
    CHECK_EQ(longProjectile.damageMultiplier, expectedDamage);
}
