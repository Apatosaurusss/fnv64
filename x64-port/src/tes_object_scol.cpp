#include "tes_object_scol.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
constexpr std::size_t kPlacementSize = 28;   // Position (12) + Rotation (12) + Scale (4)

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

// DATA stores IEEE-754 floats little-endian; assemble the word first so the host's byte order does not matter.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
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
} // namespace

BGSStaticCollection::BGSStaticCollection(ScolFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      placedObjects_(std::move(fields.placedObjects))
{
    set_form_type(kFormType);
}

ScolFields decode_scol(const std::uint8_t* payload, std::size_t size)
{
    ScolFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // ONAM opens a part and the following DATA chunks belong to it. A DATA seen before any ONAM inherits 0, which is
    // what the reference's record walk would have in memory.
    FormId currentBase = 0;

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
                result.error = "SCOL OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "MODL")
        {
            // Only MODL is a path. MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS
            // is the count-prefixed texture-swap list (UnpackTextureSwapChunkData). Reading any of those as a string
            // would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ONAM")
        {
            // One 4-byte STAT FormID naming the base object of the following part.
            if (field.payloadSize < sizeof(FormId))
            {
                result.error = "SCOL ONAM is shorter than 4 bytes";
                return result;
            }
            currentBase = read_u32(data);
        }
        else if (tag == "DATA")
        {
            // DATA is an array of 28-byte placements. A chunk that cannot supply a whole placement is malformed, not
            // a default; reading every complete entry keeps a multi-placement chunk in file order.
            if (field.payloadSize == 0 || field.payloadSize % kPlacementSize != 0)
            {
                result.error = "SCOL DATA is not a whole number of 28-byte placements";
                return result;
            }
            for (std::size_t offset = 0; offset < field.payloadSize; offset += kPlacementSize)
            {
                ScolPlacement placement;
                placement.baseObject = currentBase;
                for (int axis = 0; axis < 3; ++axis)
                {
                    placement.position[axis] = read_f32(data + offset + axis * 4);
                    placement.rotation[axis] = read_f32(data + offset + 12 + axis * 4);
                }
                placement.scale = read_f32(data + offset + 24);
                result.placedObjects.push_back(placement);
            }
        }
        // MODT/MODD/MOSD/MODS are model data and the texture-swap list, not paths, and have no consumer here.
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_scol_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_scol(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSStaticCollection(std::move(fields));
}

void register_scol_form()
{
    register_form_constructor(33, sizeof(BGSStaticCollection), &construct_scol_record);
}
