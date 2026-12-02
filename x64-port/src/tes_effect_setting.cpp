#include "tes_effect_setting.hpp"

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

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

std::int32_t read_s32(const std::uint8_t* data) noexcept
{
    return static_cast<std::int32_t>(read_u32(data));
}

// The reference reaches every float through memcpy, so copy the bit pattern rather than aliasing the wire bytes.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Chunk text consumers take a C string: the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(EffectFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("MGEF ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

// EffectSetting__EffectSettingData: 72 bytes, one dword per x86 pointer/float/int, so the DATA chunk maps field for
// field. Load zeroes the block and restores fSpeed = 1.0 before copying the chunk; an on-disk DATA therefore replaces
// every constructor default, which is why this reader simply overwrites the whole struct.
bool read_effect_data(EffectFields& result, const std::uint8_t* data, std::size_t size)
{
    if (!require_size(result, "DATA", size, EffectSetting::kDataSize))
        return false;

    EffectData& value = result.data;
    value.flags = read_u32(data + 0x00);
    value.baseCost = read_f32(data + 0x04);
    value.associatedForm = read_u32(data + 0x08);
    value.magicSchool = read_s32(data + 0x0c);
    value.resistance = read_s32(data + 0x10);
    value.counterEffectCount = read_u16(data + 0x14);
    // +0x16 is two unused bytes.
    value.light = read_u32(data + 0x18);
    value.projectileSpeed = read_f32(data + 0x1c);
    value.effectShader = read_u32(data + 0x20);
    value.enchantEffectShader = read_u32(data + 0x24);
    value.castSound = read_u32(data + 0x28);
    value.boltSound = read_u32(data + 0x2c);
    value.hitSound = read_u32(data + 0x30);
    value.areaSound = read_u32(data + 0x34);
    value.enchantmentFactor = read_f32(data + 0x38);
    value.barterFactor = read_f32(data + 0x3c);
    value.archetype = read_u32(data + 0x40);
    value.actorValue = read_s32(data + 0x44);
    return true;
}
} // namespace

EffectSetting::EffectSetting(EffectFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), model_(std::move(fields.model)),
      icon_(std::move(fields.icon)), description_(std::move(fields.description)), data_(fields.data),
      counterEffects_(std::move(fields.counterEffects))
{
    set_form_type(kFormType);
}

EffectFields decode_effect(const std::uint8_t* payload, std::size_t size)
{
    EffectFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    bool sawCounterEffect = false;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MODL")
        {
            // MODT/MODD/MOSD/MODS are model data, not paths.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ICON")
        {
            result.icon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DESC")
        {
            // TESDescription stores a plugin-file cursor in the reference and re-reads this text later; the chunk
            // payload itself is the description string.
            result.description = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            if (!read_effect_data(result, data, field.payloadSize))
                return result;
        }
        else if (tag == "ESCE")
        {
            // One MGEF FormID per counter effect. The reference AddHead's them, so its list traverses in reverse;
            // record order is kept here so the serialized sequence is reproducible.
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            result.counterEffects.push_back(read_u32(data));
            sawCounterEffect = true;
        }
        // OBND, MODT/MODD/MOSD/MODS and unknown tags are ignored because the reference switch has no default case.
    }

    // Load rewrites m_sCounterEffectCount from the list each time an ESCE resolves. With no ESCE the value declared
    // by DATA stands.
    if (sawCounterEffect)
        result.data.counterEffectCount = static_cast<std::uint16_t>(result.counterEffects.size());

    return result;
}

FormBase* construct_effect_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_effect(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) EffectSetting(std::move(fields));
}

void register_effect_form()
{
    register_form_constructor(EffectSetting::kFormType, sizeof(EffectSetting), &construct_effect_record);
}
