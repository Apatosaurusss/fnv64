#include "tes_object_ammo.hpp"

#include <array>
#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_object_ammo_effect.hpp"

namespace
{
std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::int16_t read_s16(const std::uint8_t* data) noexcept
{
    const auto bits = read_u16(data);
    return bits <= 0x7fffu ? static_cast<std::int16_t>(bits)
                           : static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(AmmoFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("AMMO ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

template <std::size_t N>
std::array<std::uint8_t, N> read_legacy_fixed_chunk(const std::uint8_t* data, std::size_t size) noexcept
{
    // TESFile::GetChunkData zeroes its destination in the owning form's ResetFormData. It copies all bytes when the
    // chunk fits; an oversized chunk copies N-1 and writes a NUL at the last destination byte, with a warning.
    std::array<std::uint8_t, N> result{};
    if (size > N)
    {
        if constexpr (N > 1)
            std::memcpy(result.data(), data, N - 1);
        result[N - 1] = 0;
    }
    else if (size != 0)
    {
        std::memcpy(result.data(), data, size);
    }
    return result;
}
} // namespace

TESAmmo::TESAmmo(AmmoFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      model_(std::move(fields.model)), icon_(std::move(fields.icon)), messageIcon_(std::move(fields.messageIcon)),
      script_(fields.script), pickupSound_(fields.pickupSound), putdownSound_(fields.putdownSound),
      projectileFlags_(fields.projectileFlags), projectile_(fields.projectile), projectileSpeed_(fields.projectileSpeed),
      shellCasing_(fields.shellCasing), damageMultiplier_(fields.damageMultiplier), speed_(fields.speed), flags_(fields.flags),
      description_(std::move(fields.description)), abbreviation_(std::move(fields.abbreviation)),
      effects_(std::move(fields.effects))
{
    set_form_type(kFormType);
}

AmmoFields decode_ammo(const std::uint8_t* payload, std::size_t size)
{
    AmmoFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
            result.editorId = read_c_string(data, field.payloadSize);
        else if (tag == "OBND")
        {
            if (!require_size(result, tag, field.payloadSize, 12))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "FULL")
            result.fullName = read_c_string(data, field.payloadSize);
        else if (tag == "MODL")
            result.model = read_c_string(data, field.payloadSize);
        else if (tag == "ICON")
            result.icon = read_c_string(data, field.payloadSize);
        else if (tag == "MICO")
            result.messageIcon = read_c_string(data, field.payloadSize);
        else if (tag == "SCRI" || tag == "YNAM" || tag == "ZNAM")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            const auto id = read_u32(data);
            if (tag == "SCRI")
                result.script = id;
            else if (tag == "YNAM")
                result.pickupSound = id;
            else
                result.putdownSound = id;
        }
        else if (tag == "DATA")
        {
            // TESAmmo::Load passes 8 to GetChunkData. Retail semantics zero-fill short chunks and truncate long ones
            // to 7 bytes plus a zero terminator; preserve that behavior without reading beyond the subrecord.
            const auto wire = read_legacy_fixed_chunk<8>(data, field.payloadSize);
            result.speed = read_f32(wire.data());
            result.flags = wire[4];
        }
        else if (tag == "DAT2")
        {
            // TESAmmo::Load likewise reads 20 bytes into a zeroed AmmoProjectileData; honor its short/oversized chunk
            // behavior while decoding the fixed-width file IDs and floats explicitly.
            const auto wire = read_legacy_fixed_chunk<20>(data, field.payloadSize);
            result.projectileFlags = wire[0];
            result.projectile = read_u32(wire.data() + 4);
            result.projectileSpeed = read_f32(wire.data() + 8);
            result.shellCasing = read_u32(wire.data() + 12);
            result.damageMultiplier = read_f32(wire.data() + 16);
        }
        else if (tag == "ONAM")
            result.description = read_c_string(data, field.payloadSize);
        else if (tag == "QNAM")
            result.abbreviation = read_c_string(data, field.payloadSize);
        else if (tag == "RLIC")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            result.effects.push_back(read_u32(data));
        }
        // Model auxiliaries and DEST/DSTD belong to components; keep their x86 layouts out of the x64 form.
    }
    return result;
}

FormBase* construct_ammo_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_ammo(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESAmmo(std::move(fields));
}

void register_ammo_form()
{
    register_form_constructor(TESAmmo::kFormType, sizeof(TESAmmo), &construct_ammo_record);
}

std::vector<TESAmmoEffect*> resolve_ammo_effects(const TESAmmo& ammo, const FormRegistry& registry)
{
    std::vector<TESAmmoEffect*> resolved;
    resolved.reserve(ammo.effects().size());
    for (const auto id : ammo.effects())
        resolved.push_back(registry.find_as<TESAmmoEffect>(id));
    return resolved;
}
