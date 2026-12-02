#include "tes_texture_set.hpp"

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
    if (size == 0)
        return {};
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// TESTexture::ReadTextureData strips one leading backslash before storing the path, and an empty chunk clears the slot.
std::string read_texture_path(const std::uint8_t* data, std::size_t size)
{
    std::string path = read_c_string(data, size);
    if (!path.empty() && path.front() == '\\')
        path.erase(path.begin());
    return path;
}

// DODT, 0x24 bytes: DecalData::Load reads sizeof(DecalData::DataRecordView) in one call.
TextureSetDecalData decode_decal(const std::uint8_t* data) noexcept
{
    TextureSetDecalData result;
    result.decalMinWidth = read_f32(data + 0x00);
    result.decalMaxWidth = read_f32(data + 0x04);
    result.decalMinHeight = read_f32(data + 0x08);
    result.decalMaxHeight = read_f32(data + 0x0c);
    result.projectionDepth = read_f32(data + 0x10);
    result.shininess = read_f32(data + 0x14);
    result.parallaxScale = read_f32(data + 0x18);
    result.parallaxPasses = data[0x1c];
    result.flags = data[0x1d];
    result.padding = {data[0x1e], data[0x1f]};
    result.color = read_u32(data + 0x20);
    return result;
}

bool require_size(TextureSetFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error =
        std::string("TXST ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

// TX00-TX05 map to the six fixed slots; a tag is only one of these six fourccs.
bool texture_slot(std::string_view tag, std::size_t& slot) noexcept
{
    // TX00..TX05: 'T','X','0',digit. The slot is the last character; the third is always '0'.
    if (tag.size() != 4 || tag[0] != 'T' || tag[1] != 'X' || tag[2] != '0' || tag[3] < '0' || tag[3] > '5')
        return false;
    slot = static_cast<std::size_t>(tag[3] - '0');
    return true;
}
} // namespace

TESTextureSet::TESTextureSet(TextureSetFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), bounds_(fields.bounds),
      textures_(std::move(fields.textures)), flags_(fields.flags), decal_(fields.decal), hasDecal_(fields.hasDecal)
{
    set_form_type(kFormType);
}

const std::string& TESTextureSet::texture(std::size_t slot) const noexcept
{
    static const std::string empty;
    return slot < textures_.size() ? textures_[slot] : empty;
}

TextureSetFields decode_texture_set(const std::uint8_t* payload, std::size_t size)
{
    TextureSetFields result;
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
            // LoadBoundData reads 12 bytes unconditionally; a shorter chunk is malformed, not a default.
            if (!require_size(result, tag, field.payloadSize, 12))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (std::size_t slot = 0; texture_slot(tag, slot))
        {
            // ReadTextureData writes the slot in place, so a later chunk for the same slot replaces the earlier path.
            result.textures[slot] = read_texture_path(data, field.payloadSize);
        }
        else if (tag == "DNAM")
        {
            // Load uses TESFileChunkData16 into iFlags: the field is a 2-byte word.
            if (!require_size(result, tag, field.payloadSize, 2))
                return result;
            result.flags = read_u16(data);
        }
        else if (tag == "DODT")
        {
            // DecalData::Load consumes the fixed 0x24-byte record in one read.
            if (!require_size(result, tag, field.payloadSize, TextureSetDecalData::kSize))
                return result;
            result.decal = decode_decal(data);
            result.hasDecal = true;
        }
        // There is no MODL/ICON/ICON2, HNAM, MNAM, TNAM or FULL case, and no default case: skip everything else.
    }
    return result;
}

FormBase* construct_texture_set_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_texture_set(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESTextureSet(std::move(fields));
}

void register_texture_set_form()
{
    register_form_constructor(TESTextureSet::kFormType, sizeof(TESTextureSet), &construct_texture_set_record);
}
