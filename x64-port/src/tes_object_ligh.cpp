#include "tes_object_ligh.hpp"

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
    const std::uint32_t bits = read_u32(data);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one
// means "the whole chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

TESObjectLIGH::TESObjectLIGH(LighFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), colour_(fields.colour), radius_(fields.radius),
      flags_(fields.flags), falloffExponent_(fields.falloffExponent), fade_(fields.fade),
      sound_(fields.sound), value_(fields.value)
{
    set_form_type(kFormType);
}

LighFields decode_ligh(const std::uint8_t* payload, std::size_t size)
{
    LighFields result;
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
            // Same 12-byte LoadBoundData chunk as STAT (0x0050e810).
            if (field.payloadSize < 12)
            {
                result.error = "LIGH OBND is shorter than 12 bytes";
                return result;
            }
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
            // Only MODL is a path. MODT/MODS are the texture list/swaps, MODD/MOSD are one-byte
            // model flags (TESModel::LoadModelData, 0x004892d0), so none of them is a string here.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // TESObjectLIGH::Load (0x0050caf0) passes 24 to TESForm::LoadData (0x004861f0), the
            // size of LightSourceData (ResetFormData, 0x0050c990, clears 0x18 bytes). Anything
            // shorter cannot supply time/radius/colour/flags/falloff/FOV.
            if (field.payloadSize < 24)
            {
                result.error = "LIGH DATA is shorter than 24 bytes";
                return result;
            }
            // 0x00 time is save-game bookkeeping and is not kept.
            result.radius = read_u32(data + 0x04);
            for (std::size_t i = 0; i < result.colour.size(); ++i)
                result.colour[i] = data[0x08 + i];
            result.flags = read_u32(data + 0x0c);
            result.falloffExponent = read_f32(data + 0x10);
            // 0x14 FOV is not kept.
            if (result.falloffExponent == 0.0f)
                result.falloffExponent = 1.0f;   // reference replaces a zero falloff after the chunk
            // The generic tail of TESForm::LoadData consumes the TESValueForm (0x8c) from +0x18
            // when the chunk is long enough; the TESWeightForm at +0x1c is dropped.
            if (field.payloadSize >= 28)
                result.value = static_cast<std::int32_t>(read_u32(data + 0x18));
        }
        else if (tag == "FNAM")
        {
            // Not the falloff exponent: Load writes this straight into fFade at 0xb4.
            if (field.payloadSize < 4)
            {
                result.error = "LIGH FNAM is shorter than 4 bytes";
                return result;
            }
            result.fade = read_f32(data);
        }
        else if (tag == "SNAM")
        {
            if (field.payloadSize < 4)
            {
                result.error = "LIGH SNAM is shorter than 4 bytes";
                return result;
            }
            result.sound = read_u32(data);
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_ligh_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_ligh(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectLIGH(std::move(fields));
}

void register_ligh_form()
{
    register_form_constructor(30, sizeof(TESObjectLIGH), &construct_ligh_record);
}
