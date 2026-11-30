#include "tes_image_space.hpp"

#include <array>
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

// Decodes the 0x98-byte DNAM block field by field at the offsets documented in the header.
ImgsData decode_data(const std::uint8_t* data) noexcept
{
    ImgsData result;
    result.eyeAdaptSpeed = read_f32(data + 0x00);
    result.blurRadius = read_f32(data + 0x04);
    result.blurPasses = read_f32(data + 0x08);
    result.emissiveMult = read_f32(data + 0x0c);
    result.targetLuminance = read_f32(data + 0x10);
    result.upperLuminanceClamp = read_f32(data + 0x14);
    result.brightScale = read_f32(data + 0x18);
    result.brightClamp = read_f32(data + 0x1c);
    result.luminanceRampNoTex = read_f32(data + 0x20);
    result.luminanceRampMin = read_f32(data + 0x24);
    result.luminanceRampMax = read_f32(data + 0x28);
    result.sunlightDimmer = read_f32(data + 0x2c);
    result.grassDimmer = read_f32(data + 0x30);
    result.treeDimmer = read_f32(data + 0x34);
    result.skinDimmer = read_f32(data + 0x38);

    result.bloomBlurRadius = read_f32(data + 0x3c);
    result.bloomAlphaMultInterior = read_f32(data + 0x40);
    result.bloomAlphaMultExterior = read_f32(data + 0x44);

    result.getHitBlurRadius = read_f32(data + 0x48);
    result.getHitBlurDampingConstant = read_f32(data + 0x4c);
    result.getHitDampingConstant = read_f32(data + 0x50);

    result.nightEyeTintRed = read_f32(data + 0x54);
    result.nightEyeTintGreen = read_f32(data + 0x58);
    result.nightEyeTintBlue = read_f32(data + 0x5c);
    result.nightEyeBrightness = read_f32(data + 0x60);

    result.cinematicSaturation = read_f32(data + 0x64);
    result.cinematicContrastAverageLuminance = read_f32(data + 0x68);
    result.cinematicContrast = read_f32(data + 0x6c);
    result.cinematicBrightness = read_f32(data + 0x70);
    result.cinematicTintRed = read_f32(data + 0x74);
    result.cinematicTintGreen = read_f32(data + 0x78);
    result.cinematicTintBlue = read_f32(data + 0x7c);
    result.cinematicTintValue = read_f32(data + 0x80);

    for (std::size_t word = 0; word < result.unused.size(); ++word)
        result.unused[word] = read_u32(data + 0x84 + word * 4);
    result.flags = data[0x94];
    result.unusedTail[0] = data[0x95];
    result.unusedTail[1] = data[0x96];
    result.unusedTail[2] = data[0x97];
    return result;
}
} // namespace

TESImageSpace::TESImageSpace(ImageSpaceFields fields)
    : editorId_(std::move(fields.editorId)), data_(fields.data)
{
    set_form_type(kFormType);
}

ImageSpaceFields decode_image_space(const std::uint8_t* payload, std::size_t size)
{
    ImageSpaceFields result;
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
        else if (tag == "DNAM")
        {
            // Load copies min(chunk, 0x98) into a zeroed local, then for a short (legacy) chunk expands it:
            // first 0x38 bytes stay, the next dword becomes 1.0f, and the source tail from +0x38 shifts to +0x3C.
            std::array<std::uint8_t, ImgsData::kSize> block{};
            const std::size_t copied = field.payloadSize < block.size() ? field.payloadSize : block.size();
            if (copied >= block.size())
            {
                std::memcpy(block.data(), data, block.size());
            }
            else
            {
                const std::size_t head = copied < 0x38 ? copied : 0x38;
                std::memcpy(block.data(), data, head);
                const float one = 1.0f;
                std::memcpy(block.data() + 0x38, &one, sizeof(one));
                if (copied > 0x38)
                {
                    const std::size_t tail = copied - 0x38 < 0x5C ? copied - 0x38 : 0x5C;
                    std::memcpy(block.data() + 0x3C, data + 0x38, tail);
                }
            }
            result.data = decode_data(block.data());
            // Bytes past 0x98 are not part of the struct; Load copies sizeof(data) and ignores the rest.
        }
        // OBND belongs to TESForm::readOBNDSubRecord and has no TESImageSpace member; everything else is ignored,
        // as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_image_space_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_image_space(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESImageSpace(std::move(fields));
}

void register_image_space_form()
{
    register_form_constructor(TESImageSpace::kFormType, sizeof(TESImageSpace), &construct_image_space_record);
}
