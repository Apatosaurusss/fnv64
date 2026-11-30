#include "tes_object_weap_data.hpp"

#include <algorithm>
#include <cstring>

namespace
{
constexpr std::size_t kProjectileIdOffset = 0x24;
constexpr std::size_t kGripAnimationOffset = 0x0d;
constexpr std::size_t kAttackAnimationOffset = 0x29;
constexpr std::size_t kProjectileCountOffset = 0x2a;
constexpr std::size_t kWeaponSkillOffset = 0x68;
constexpr std::size_t kLimbDamageMultiplierOffset = 0x74;
constexpr std::size_t kResistanceTypeOffset = 0x78;
constexpr std::size_t kMinimumFireDelayOffset = 0x80;
constexpr std::size_t kMaximumFireDelayOffset = 0x84;

std::uint32_t read_u32(const std::uint8_t* bytes) noexcept
{
    return static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) |
           (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
}

void write_float(std::uint8_t* bytes, float value) noexcept
{
    static_assert(sizeof(value) == sizeof(std::uint32_t));
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    for (unsigned shift = 0; shift < 32; shift += 8)
        bytes[shift / 8] = static_cast<std::uint8_t>(bits >> shift);
}

float read_float(const std::uint8_t* bytes) noexcept
{
    const std::uint32_t bits = read_u32(bytes);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::int32_t read_i32(const std::uint8_t* bytes) noexcept
{
    const auto bits = read_u32(bytes);
    std::int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool valid_resistance(std::int32_t value) noexcept
{
    switch (value)
    {
    case 18:
    case 19:
    case 20:
    case 52:
    case 58:
    case 59:
    case 60:
    case 61:
        return true;
    default:
        return false;
    }
}

template <std::size_t N>
bool copy_fixed_chunk(std::array<std::uint8_t, N>& destination, const std::uint8_t* bytes, std::size_t size)
{
    if (bytes == nullptr && size != 0)
        return false;
    const std::size_t copied = size > N ? N - 1 : size;
    if (copied != 0)
        std::copy_n(bytes, copied, destination.begin());
    if (size > N)
        destination.back() = 0;
    return true;
}
} // namespace

FormId WeaponDnam::projectile_id() const noexcept
{
    return read_u32(wire.data() + kProjectileIdOffset);
}

float WeaponDnam::limb_damage_multiplier() const noexcept
{
    return read_float(wire.data() + kLimbDamageMultiplierOffset);
}

float WeaponDnam::minimum_fire_delay() const noexcept
{
    return read_float(wire.data() + kMinimumFireDelayOffset);
}

float WeaponDnam::maximum_fire_delay() const noexcept
{
    return read_float(wire.data() + kMaximumFireDelayOffset);
}

WeaponDnamResult decode_weapon_dnam(const std::uint8_t* bytes, std::size_t size, std::uint32_t formVersion)
{
    WeaponDnamResult result;
    if (bytes == nullptr && size != 0)
    {
        result.error = "WEAP DNAM has a null payload";
        return result;
    }

    write_float(result.data.wire.data() + kMinimumFireDelayOffset, 0.1f);
    write_float(result.data.wire.data() + kMaximumFireDelayOffset, 0.5f);

    if (formVersion < 14 && size > WeaponDnam::kWireSize)
    {
        result.error = "legacy WEAP DNAM exceeds the reference data block";
        return result;
    }

    const std::size_t copied = formVersion >= 14 && size > WeaponDnam::kWireSize
                                   ? WeaponDnam::kWireSize - 1
                                   : std::min(size, WeaponDnam::kWireSize);
    if (copied != 0)
        std::copy_n(bytes, copied, result.data.wire.begin());
    if (formVersion >= 14 && size > WeaponDnam::kWireSize)
        result.data.wire.back() = 0; // TESFile::GetChunkData's overlength terminator behavior.

    auto& wire = result.data.wire;
    auto& attackAnimation = wire[kAttackAnimationOffset];
    if (formVersion < 12)
    {
        if (attackAnimation < 168 && attackAnimation >= 56)
        {
            attackAnimation = static_cast<std::uint8_t>(attackAnimation + 18);
            if (attackAnimation < 168 && attackAnimation >= 86)
                attackAnimation = static_cast<std::uint8_t>(attackAnimation + 6);
        }
    }
    else if (formVersion < 14)
    {
        if (attackAnimation < 168 && attackAnimation >= 86)
            attackAnimation = static_cast<std::uint8_t>(attackAnimation + 6);
    }
    else
    {
        const auto grip = wire[kGripAnimationOffset];
        if (!((grip >= 230 && grip <= 235) || grip == 255))
            wire[kGripAnimationOffset] = 255;

        if (read_float(wire.data() + kLimbDamageMultiplierOffset) <= 0.0f)
            write_float(wire.data() + kLimbDamageMultiplierOffset, 1.0f);

        const auto skill = read_i32(wire.data() + kWeaponSkillOffset);
        if (skill < 32 || skill >= 46)
        {
            wire[kWeaponSkillOffset] = 45;
            wire[kWeaponSkillOffset + 1] = 0;
            wire[kWeaponSkillOffset + 2] = 0;
            wire[kWeaponSkillOffset + 3] = 0;
        }

        const auto resistance = read_i32(wire.data() + kResistanceTypeOffset);
        if (!valid_resistance(resistance) && resistance != -1)
        {
            std::fill_n(wire.data() + kResistanceTypeOffset, 4, std::uint8_t{0xff});
        }
    }

    if (static_cast<std::int8_t>(wire[0]) >= 14)
        wire[0] = 0;
    return result;
}

WeaponCriticalBlock::WeaponCriticalBlock() noexcept
{
    write_float(wire.data() + 4, 1.0f);
    wire[8] = 1; // TESObjectWEAP::ResetFormData defaults m_bEffectOnDeath to true.
}

std::uint16_t WeaponCriticalBlock::damage() const noexcept
{
    return static_cast<std::uint16_t>(wire[0]) | (static_cast<std::uint16_t>(wire[1]) << 8);
}

float WeaponCriticalBlock::chance_multiplier() const noexcept
{
    return read_float(wire.data() + 4);
}

FormId WeaponCriticalBlock::effect_id() const noexcept
{
    return read_u32(wire.data() + 12);
}

WeaponVatsBlock::WeaponVatsBlock() noexcept
{
    wire[16] = 1; // TESObjectWEAP::ResetFormData defaults bSilent to true.
}

FormId WeaponVatsBlock::attack_spell_id() const noexcept
{
    return read_u32(wire.data());
}

float WeaponVatsBlock::skill() const noexcept
{
    return read_float(wire.data() + 4);
}

float WeaponVatsBlock::damage_multiplier() const noexcept
{
    return read_float(wire.data() + 8);
}

float WeaponVatsBlock::action_point_cost() const noexcept
{
    return read_float(wire.data() + 12);
}

WeaponCriticalResult decode_weapon_critical(const std::uint8_t* bytes, std::size_t size)
{
    WeaponCriticalResult result;
    if (!copy_fixed_chunk(result.data.wire, bytes, size))
        result.error = "WEAP CRDT has a null payload";
    return result;
}

WeaponVatsResult decode_weapon_vats(const std::uint8_t* bytes, std::size_t size)
{
    WeaponVatsResult result;
    if (!copy_fixed_chunk(result.data.wire, bytes, size))
        result.error = "WEAP VATS has a null payload";
    return result;
}
