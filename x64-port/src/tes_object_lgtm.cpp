#include "tes_object_lgtm.hpp"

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

float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value;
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
} // namespace

BGSLightingTemplate::BGSLightingTemplate(LgtmFields fields)
    : editorId_(std::move(fields.editorId)), data_(fields.data)
{
    set_form_type(kFormType);
}

LgtmFields decode_lgtm(const std::uint8_t* payload, std::size_t size)
{
    LgtmFields result;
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
        else if (tag == "DATA")
        {
            // Load (0x005268a0) calls ReadTypedData(apFile, &Data, sizeof(Data)) with Data being the
            // 0x2c-byte InteriorData; GetChunkData zero-fills the destination and copies min(chunk, 44), so a short
            // chunk decodes its leading bytes and leaves the rest zero.
            std::uint8_t block[sizeof(LgtmData)] = {};
            const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
            std::memcpy(block, data, copied);
            result.data.ambientColor = read_u32(block + 0x00);
            result.data.directionalColor = read_u32(block + 0x04);
            result.data.fogColor = read_u32(block + 0x08);
            result.data.fogNear = read_f32(block + 0x0c);
            result.data.fogFar = read_f32(block + 0x10);
            result.data.directionalRotationXY = read_u32(block + 0x14);
            result.data.directionalRotationZ = read_u32(block + 0x18);
            result.data.directionalFade = read_f32(block + 0x1c);
            result.data.fogClipDistance = read_f32(block + 0x20);
            result.data.fogPower = read_f32(block + 0x24);
            result.data.trailingValue = read_u32(block + 0x28);
            // Bytes past 44 are not part of InteriorData and are ignored, as ReadTypedData copies at most 44.
        }
        // OBND belongs to TESForm::readOBNDSubRecord and has no BGSLightingTemplate member; everything else is
        // ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_lgtm_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_lgtm(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSLightingTemplate(std::move(fields));
}

void register_lgtm_form()
{
    register_form_constructor(BGSLightingTemplate::kFormType, sizeof(BGSLightingTemplate),
                              &construct_lgtm_record);
}
