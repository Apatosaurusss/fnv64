#include "tes_object_expl.hpp"

#include <cstring>
#include <new>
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

// GetChunkData/ReadTypedData read a fixed width unconditionally; a chunk that cannot supply it is malformed.
bool require_size(ExplFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("EXPL ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

BGSExplosion::BGSExplosion(ExplFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), enchantment_(fields.enchantment),
      enchantmentAmount_(fields.enchantmentAmount), imageSpaceModifier_(fields.imageSpaceModifier), force_(fields.force),
      damage_(fields.damage), radius_(fields.radius), light_(fields.light), sound1_(fields.sound1), flags_(fields.flags),
      isRadius_(fields.isRadius), impactDataSet_(fields.impactDataSet), sound2_(fields.sound2),
      radiationLevel_(fields.radiationLevel), radiationDissipationTime_(fields.radiationDissipationTime),
      radiationRadius_(fields.radiationRadius), soundLevel_(fields.soundLevel),
      placedImpactObject_(fields.placedImpactObject)
{
    set_form_type(kFormType);
}

ExplFields decode_expl(const std::uint8_t* payload, std::size_t size)
{
    ExplFields result;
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
        else if (tag == "EITM" || tag == "ENAM")
        {
            // TESEnchantableForm's object effect; Load accepts either fourcc and stores the 32-bit value.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint32_t)))
                return result;
            result.enchantment = read_u32(data);
        }
        else if (tag == "EAMT" || tag == "ANAM")
        {
            // TESEnchantableForm's capacity, read with GetChunkData(&amount) as a 16-bit value.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint16_t)))
                return result;
            result.enchantmentAmount = read_u16(data);
        }
        else if (tag == "MNAM")
        {
            // Image space modifier (IMAD); the reference reads a 32-bit value into the image-space form slot.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint32_t)))
                return result;
            result.imageSpaceModifier = read_u32(data);
        }
        else if (tag == "DATA")
        {
            // ReadTypedData(apFile, &Data, 0x34) consumes the fixed ExplosionEffectSettings block. Anything shorter
            // leaves fields the reference would still read, so reject it instead of zero-filling.
            if (!require_size(result, tag, field.payloadSize, BGSExplosion::kDataSize))
                return result;
            result.force = read_f32(data + 0x00);
            result.damage = read_f32(data + 0x04);
            result.radius = read_f32(data + 0x08);
            result.light = read_u32(data + 0x0c);
            result.sound1 = read_u32(data + 0x10);
            result.flags = read_u32(data + 0x14);
            result.isRadius = read_f32(data + 0x18);
            result.impactDataSet = read_u32(data + 0x1c);
            result.sound2 = read_u32(data + 0x20);
            result.radiationLevel = read_f32(data + 0x24);
            result.radiationDissipationTime = read_f32(data + 0x28);
            result.radiationRadius = read_f32(data + 0x2c);
            result.soundLevel = read_u32(data + 0x30);
        }
        else if (tag == "INAM")
        {
            // Placed impact object; pImpactPlacedObject in the reference.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint32_t)))
                return result;
            result.placedImpactObject = read_u32(data);
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_expl_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_expl(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSExplosion(std::move(fields));
}

void register_expl_form()
{
    register_form_constructor(BGSExplosion::kFormType, sizeof(BGSExplosion), &construct_expl_record);
}
