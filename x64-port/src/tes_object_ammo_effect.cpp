#include "tes_object_ammo_effect.hpp"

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
    const auto bits = read_u16(data);
    return bits <= 0x7fffu ? static_cast<std::int16_t>(bits)
                           : static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
}

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(AmmoEffectFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("AMEF ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

TESAmmoEffect::TESAmmoEffect(AmmoEffectFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)), data_(fields.data)
{
    set_form_type(kFormType);
}

AmmoEffectFields decode_ammo_effect(const std::uint8_t* payload, std::size_t size)
{
    AmmoEffectFields result;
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
        else if (tag == "DATA")
        {
            if (!require_size(result, tag, field.payloadSize, result.data.size()))
                return result;
            std::memcpy(result.data.data(), data, result.data.size());
        }
        // Unknown tags are ignored, matching TESAmmoEffect::Load's switch.
    }
    return result;
}

FormBase* construct_ammo_effect_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_ammo_effect(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESAmmoEffect(std::move(fields));
}

void register_ammo_effect_form()
{
    register_form_constructor(TESAmmoEffect::kFormType, sizeof(TESAmmoEffect), &construct_ammo_effect_record);
}
