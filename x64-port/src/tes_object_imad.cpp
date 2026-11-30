#include "tes_object_imad.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// The reference reaches its floats through unaligned 32-bit loads, so the bit pattern is copied rather than aliased.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Chunk consumers take a C string: the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(ImadFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("IMAD ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

// Decodes the 0xf4-byte DNAM block field by field at the offsets documented in the header.
ImadData decode_data(const std::uint8_t* data) noexcept
{
    ImadData result;
    result.flags = read_u32(data + 0x000);
    result.duration = read_f32(data + 0x004);
    for (std::size_t channel = 0; channel < result.parameterKeyCounts.size(); ++channel)
    {
        for (std::size_t column = 0; column < result.parameterKeyCounts[channel].size(); ++column)
        {
            const std::size_t offset = 0x008 + channel * 8 + column * 4;
            result.parameterKeyCounts[channel][column] = read_u32(data + offset);
        }
    }
    result.tintColorKeys = read_u32(data + 0x0b0);
    result.blurRadiusKeys = read_u32(data + 0x0b4);
    result.doubleVisionKeys = read_u32(data + 0x0b8);
    result.radialBlurStrengthKeys = read_u32(data + 0x0bc);
    result.radialBlurRampUpKeys = read_u32(data + 0x0c0);
    result.radialBlurStartKeys = read_u32(data + 0x0c4);
    result.radialBlurUseTarget = read_u32(data + 0x0c8);
    result.radialBlurCenterX = read_f32(data + 0x0cc);
    result.radialBlurCenterY = read_f32(data + 0x0d0);
    result.depthOfFieldStrengthKeys = read_u32(data + 0x0d4);
    result.depthOfFieldDistanceKeys = read_u32(data + 0x0d8);
    result.depthOfFieldRangeKeys = read_u32(data + 0x0dc);
    result.depthOfFieldUseTarget = data[0x0e0];
    result.depthOfFieldFlags = data[0x0e1];
    result.unused[0] = data[0x0e2];
    result.unused[1] = data[0x0e3];
    result.radialBlurRampDownKeys = read_u32(data + 0x0e4);
    result.radialBlurDownStartKeys = read_u32(data + 0x0e8);
    result.fadeColorKeys = read_u32(data + 0x0ec);
    result.motionBlurStrengthKeys = read_u32(data + 0x0f0);
    return result;
}
} // namespace

TESImageSpaceModifier::TESImageSpaceModifier(ImadFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), data_(fields.data),
      hasData_(fields.hasData), introSound_(fields.introSound), outroSound_(fields.outroSound)
{
    set_form_type(kFormType);
}

ImadFields decode_imad(const std::uint8_t* payload, std::size_t size)
{
    ImadFields result;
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
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DNAM")
        {
            // The reference loads this block whole (GetChunkData(&Data, sizeof(Data))); GetChunkData zero-fills the
            // destination and copies min(chunk, 0xf4), so a short block decodes its leading bytes and leaves the rest
            // zero.
            std::uint8_t block[ImadData::kSize] = {};
            const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
            std::memcpy(block, data, copied);
            result.data = decode_data(block);
            result.hasData = true;
        }
        else if (tag == "RDSD" || tag == "RDSI")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            const FormId id = read_u32(data);
            if (tag == "RDSD")
                result.introSound = id;
            else
                result.outroSound = id;
        }
        // OBND is TESForm bounds and the key-list subrecords are interpolator payloads; neither is kept by this data
        // class. Everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_imad_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_imad(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESImageSpaceModifier(std::move(fields));
}

void register_imad_form()
{
    register_form_constructor(TESImageSpaceModifier::kFormType, sizeof(TESImageSpaceModifier), &construct_imad_record);
}
