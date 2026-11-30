#include "tes_object_weap_data.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <vector>

namespace
{
void put_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        bytes[offset + shift / 8] = static_cast<std::uint8_t>(value >> shift);
}
} // namespace

TEST_CASE(weapon_dnam_keeps_form_ids_fixed_width_and_defaults_missing_delays)
{
    std::vector<std::uint8_t> bytes(0x30);
    bytes[0] = 3;
    put_u32(bytes, 0x24, 0x12345678);
    const auto decoded = decode_weapon_dnam(bytes.data(), bytes.size(), 14);
    CHECK(decoded.error.empty());
    CHECK_EQ(decoded.data.weapon_type(), 3u);
    CHECK_EQ(decoded.data.projectile_id(), 0x12345678u);
    CHECK_EQ(decoded.data.minimum_fire_delay(), 0.1f);
    CHECK_EQ(decoded.data.maximum_fire_delay(), 0.5f);
    static_assert(sizeof(FormId) == 4);
}

TEST_CASE(weapon_dnam_applies_the_two_legacy_animation_migrations)
{
    std::vector<std::uint8_t> oldBytes(0x2c);
    oldBytes[0x29] = 70;
    auto old = decode_weapon_dnam(oldBytes.data(), oldBytes.size(), 11);
    CHECK(old.error.empty());
    CHECK_EQ(old.data.attack_animation(), 94u); // 70 + 18, then the second old-range adjustment + 6.
    CHECK_EQ(old.data.minimum_fire_delay(), 0.1f);

    std::vector<std::uint8_t> middleBytes(0x2c);
    middleBytes[0x29] = 86;
    auto middle = decode_weapon_dnam(middleBytes.data(), middleBytes.size(), 12);
    CHECK(middle.error.empty());
    CHECK_EQ(middle.data.attack_animation(), 92u);
}

TEST_CASE(weapon_dnam_applies_current_version_sanitization)
{
    std::vector<std::uint8_t> bytes(WeaponDnam::kWireSize);
    bytes[0] = 14;
    bytes[0x0d] = 10;
    bytes[0x29] = 168;
    put_u32(bytes, 0x68, 7);
    put_u32(bytes, 0x74, 0);
    put_u32(bytes, 0x78, 4);

    const auto decoded = decode_weapon_dnam(bytes.data(), bytes.size(), 14);
    CHECK(decoded.error.empty());
    CHECK_EQ(decoded.data.weapon_type(), 0u);
    CHECK_EQ(decoded.data.grip_animation(), 255u);
    CHECK_EQ(decoded.data.attack_animation(), 168u);
    CHECK_EQ(decoded.data.limb_damage_multiplier(), 1.0f);
    CHECK_EQ(decoded.data.wire[0x68], 45u);
    CHECK_EQ(decoded.data.wire[0x78], 0xffu);

    bytes[0] = 0xff; // The reference field is signed char; negative values do not satisfy `>= 14`.
    const auto signedType = decode_weapon_dnam(bytes.data(), bytes.size(), 14);
    CHECK_EQ(signedType.data.weapon_type(), 0xffu);
}

TEST_CASE(weapon_dnam_matches_chunk_copy_truncation_and_rejects_bad_legacy_size)
{
    std::vector<std::uint8_t> shortBytes{1, 2, 3};
    const auto shortDecoded = decode_weapon_dnam(shortBytes.data(), shortBytes.size(), 14);
    CHECK(shortDecoded.error.empty());
    CHECK_EQ(shortDecoded.data.wire[0], 1u);
    CHECK_EQ(shortDecoded.data.wire[3], 0u);

    std::vector<std::uint8_t> longBytes(WeaponDnam::kWireSize + 2, 0x7a);
    const auto currentDecoded = decode_weapon_dnam(longBytes.data(), longBytes.size(), 14);
    CHECK(currentDecoded.error.empty());
    CHECK_EQ(currentDecoded.data.wire[WeaponDnam::kWireSize - 2], 0x7au);
    CHECK_EQ(currentDecoded.data.wire.back(), 0u);
    CHECK(!decode_weapon_dnam(longBytes.data(), longBytes.size(), 13).error.empty());
    CHECK(!decode_weapon_dnam(nullptr, 1, 14).error.empty());
}
