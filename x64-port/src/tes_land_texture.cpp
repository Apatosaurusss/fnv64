#include "tes_land_texture.hpp"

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

// TESFile::GetChunkData copies min(chunkSize, width) and leaves the rest of the destination untouched. The caller
// decides what the untouched tail should be: zeroed for the locals TNAM/GNAM use, the seeded member for HNAM/SNAM.
template <std::size_t N>
void overlay_fixed(std::uint8_t (&dest)[N], const std::uint8_t* data, std::uint32_t size) noexcept
{
    const std::size_t copied = size < N ? static_cast<std::size_t>(size) : N;
    if (copied != 0)
        std::memcpy(dest, data, copied);
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    if (size == 0)
        return {};
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

TESLandTexture::TESLandTexture(LandTextureFields fields)
    : editorId_(std::move(fields.editorId)), textureSet_(fields.textureSet), havok_(fields.havok),
      specularExponent_(fields.specularExponent), grass_(std::move(fields.grass))
{
    set_form_type(kFormType);
}

LandTextureFields decode_land_texture(const std::uint8_t* payload, std::size_t size)
{
    LandTextureFields result;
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
            // SetEditorID_AtRuntime after GetChunkData(editorID, 0x200): a chunk longer than 0x200 keeps its first
            // 511 characters because byte 0x1ff is forced to NUL.
            const std::size_t available = field.payloadSize > LandTextureFields::kEditorIdLimit
                                              ? LandTextureFields::kEditorIdLimit - 1
                                              : static_cast<std::size_t>(field.payloadSize);
            result.editorId = read_c_string(data, available);
        }
        else if (tag == "OBND")
        {
            // readOBNDSubRecord consumes 12 bytes, but TESLandTexture has no bounds member in its 0x28-byte layout and
            // the reference keeps nothing from it, so the chunks are skipped. A short one reads fewer bytes harmlessly.
        }
        else if (tag == "TNAM")
        {
            // Load reads a zeroed local unsigned int: the BGSTextureSet FormID, not a texture path.
            std::uint8_t word[sizeof(FormId)] = {};
            overlay_fixed(word, data, field.payloadSize);
            result.textureSet = read_u32(word);
        }
        else if (tag == "HNAM")
        {
            // GetChunkData(&HavokData, 3) writes straight into the member ResetFormData seeded with {2, 30, 30}, so a
            // short chunk keeps the defaults for the bytes it does not cover.
            std::uint8_t bytes[LandTextureHavokData::kSize] = {result.havok.parameter1, result.havok.parameter2,
                                                               result.havok.parameter3};
            overlay_fixed(bytes, data, field.payloadSize);
            result.havok.parameter1 = bytes[0];
            result.havok.parameter2 = bytes[1];
            result.havok.parameter3 = bytes[2];
        }
        else if (tag == "SNAM")
        {
            // One byte into the live member; an empty chunk writes nothing, keeping the ResetFormData default of 30.
            if (field.payloadSize != 0)
                result.specularExponent = data[0];
        }
        else if (tag == "GNAM")
        {
            // A zeroed local FormID, appended to the grass list only when non-zero. Repeated tags append in file order.
            std::uint8_t word[sizeof(FormId)] = {};
            overlay_fixed(word, data, field.payloadSize);
            const FormId grass = read_u32(word);
            if (grass != 0)
                result.grass.push_back(grass);
        }
        // Unknown tags (MNAM, ...) are ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_land_texture_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_land_texture(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESLandTexture(std::move(fields));
}

void register_land_texture_form()
{
    register_form_constructor(TESLandTexture::kFormType, sizeof(TESLandTexture), &construct_land_texture_record);
}
