#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_store.hpp"

// WeaponProperties::DNAM is 0xcc bytes in the x86 reference. Keep its exact fixed-width wire payload; its projectile
// slot at +0x24 is a serialized FormID, never a native pointer. The x64 object must not reinterpret this as the old
// WeaponProperties class.
struct WeaponDnam
{
    static constexpr std::size_t kWireSize = 0xcc;
    std::array<std::uint8_t, kWireSize> wire{};

    std::uint8_t weapon_type() const noexcept { return wire[0]; }
    FormId projectile_id() const noexcept;
    std::uint8_t attack_animation() const noexcept { return wire[0x29]; }
    std::uint8_t projectile_count() const noexcept { return wire[0x2a]; }
    float limb_damage_multiplier() const noexcept;
    std::uint8_t grip_animation() const noexcept { return wire[0x0d]; }
    float minimum_fire_delay() const noexcept;
    float maximum_fire_delay() const noexcept;
};

struct WeaponDnamResult
{
    WeaponDnam data;
    std::string error;
};

// Matches the retail TESObjectWEAP::LoadForm DNAM copy defaults and form-version animation migration for little-endian
// Windows plugin data. Endian conversion for Xbox data is outside this parser.
WeaponDnamResult decode_weapon_dnam(const std::uint8_t* bytes, std::size_t size, std::uint32_t formVersion);
