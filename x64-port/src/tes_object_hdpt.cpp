#include "tes_object_hdpt.hpp"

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

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// Load reads these through GetChunkData(&value); a chunk that cannot supply the word is malformed.
bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag,
                  std::string& error)
{
    if (size < 4)
    {
        error = std::string("HDPT ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

BGSHeadPart::BGSHeadPart(HdptFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), partFlags_(fields.partFlags), partType_(fields.partType),
      textureSet_(fields.textureSet), extraParts_(std::move(fields.extraParts))
{
    set_form_type(kFormType);
}

HdptFields decode_hdpt(const std::uint8_t* payload, std::size_t size)
{
    HdptFields result;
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
            if (field.payloadSize < 12)
            {
                result.error = "HDPT OBND is shorter than 12 bytes";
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
            // MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the count-prefixed
            // texture-swap list (TESModel::LoadModelData). Reading any of those as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Load does GetChunkData(&cFlags, 1); without the byte ResetFormData's 0 is all the record can mean.
            if (field.payloadSize < 1)
            {
                result.error = "HDPT DATA is shorter than 1 byte";
                return result;
            }
            result.partFlags = data[0];
        }
        else if (tag == "HNAM")
        {
            // AddExtraPart appends one FormID per chunk; keep every HNAM in record order.
            FormId part = 0;
            if (!read_form_id(data, field.payloadSize, part, "HNAM", result.error))
                return result;
            result.extraParts.push_back(part);
        }
        else if (tag == "PNAM")
        {
            // The type is a 4-byte word on the wire; FNV uses 0-6, so part_type() exposes the byte view.
            if (field.payloadSize < 4)
            {
                result.error = "HDPT PNAM is shorter than 4 bytes";
                return result;
            }
            result.partType = read_u32(data);
        }
        else if (tag == "TNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.textureSet, "TNAM", result.error))
                return result;
        }
        // MODT/MODD/MOSD/MODS and everything else are ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_hdpt_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_hdpt(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSHeadPart(std::move(fields));
}

void register_hdpt_form()
{
    register_form_constructor(9, sizeof(BGSHeadPart), &construct_hdpt_record);
}
