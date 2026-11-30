#include "tes_object_proj.hpp"

#include <cstring>
#include <new>
#include <string>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::int16_t read_s16(const std::uint8_t* data) noexcept
{
    return static_cast<std::int16_t>(read_u16(data));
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

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(ProjFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("PROJ ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

BGSProjectile::BGSProjectile(ProjFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), flags_(fields.flags), type_(fields.type), gravity_(fields.gravity),
      speed_(fields.speed), range_(fields.range), light_(fields.light), muzzleFlashLight_(fields.muzzleFlashLight),
      tracerChance_(fields.tracerChance), explosionAltTriggerProximity_(fields.explosionAltTriggerProximity),
      explosionAltTriggerTimer_(fields.explosionAltTriggerTimer), explosion_(fields.explosion), sound_(fields.sound),
      muzzleFlashDuration_(fields.muzzleFlashDuration), fadeDuration_(fields.fadeDuration), impactForce_(fields.impactForce),
      countdownSound_(fields.countdownSound), disableSound_(fields.disableSound),
      defaultWeaponSource_(fields.defaultWeaponSource), rotationX_(fields.rotationX), rotationY_(fields.rotationY),
      rotationZ_(fields.rotationZ), bouncyMult_(fields.bouncyMult), soundLevel_(fields.soundLevel)
{
    set_form_type(kFormType);
}

ProjFields decode_proj(const std::uint8_t* payload, std::size_t size)
{
    ProjFields result;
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
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "OBND")
        {
            // LoadBoundData reads 12 bytes unconditionally; a shorter chunk is a malformed record, not a default.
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
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MODL")
        {
            // MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the count-prefixed
            // texture-swap list (TESModel::LoadModelData). Reading any of those as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // ReadTypedData(apFile, &Data, 0x54) consumes the fixed Properties block. The live block is initialized by
            // InitializeDefaults, so a short chunk must keep the values it does not cover rather than zeroing them.
            ProjFields defaults;
            std::uint8_t block[BGSProjectile::kDataSize];
            std::memcpy(block, &defaults.flags, sizeof(block));
            const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
            std::memcpy(block, data, copied);
            result.flags = read_u16(block + 0x00);
            result.type = read_u16(block + 0x02);
            result.gravity = read_f32(block + 0x04);
            result.speed = read_f32(block + 0x08);
            result.range = read_f32(block + 0x0c);
            result.light = read_u32(block + 0x10);
            result.muzzleFlashLight = read_u32(block + 0x14);
            result.tracerChance = read_f32(block + 0x18);
            result.explosionAltTriggerProximity = read_f32(block + 0x1c);
            result.explosionAltTriggerTimer = read_f32(block + 0x20);
            result.explosion = read_u32(block + 0x24);
            result.sound = read_u32(block + 0x28);
            result.muzzleFlashDuration = read_f32(block + 0x2c);
            result.fadeDuration = read_f32(block + 0x30);
            result.impactForce = read_f32(block + 0x34);
            result.countdownSound = read_u32(block + 0x38);
            result.disableSound = read_u32(block + 0x3c);
            result.defaultWeaponSource = read_u32(block + 0x40);
            result.rotationX = read_f32(block + 0x44);
            result.rotationY = read_f32(block + 0x48);
            result.rotationZ = read_f32(block + 0x4c);
            result.bouncyMult = read_f32(block + 0x50);
        }
        else if (tag == "VNAM")
        {
            // Load reads a 32-bit sound level and clamps anything above 3 to 1.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint32_t)))
                return result;
            const auto level = read_u32(data);
            result.soundLevel = static_cast<std::uint8_t>(level > 3 ? 1 : level);
        }
        // DEST/DSTD are skipped until BGSDestructibleObjectForm is ported. NAM1/NAM2 are the muzzle-flash model and its
        // texture swaps, not this class's model. Everything else is ignored because the reference switch has no default.
    }
    return result;
}

FormBase* construct_proj_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_proj(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSProjectile(std::move(fields));
}

void register_proj_form()
{
    register_form_constructor(51, sizeof(BGSProjectile), &construct_proj_record);
}
