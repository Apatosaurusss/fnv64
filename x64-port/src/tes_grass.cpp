#include "tes_grass.hpp"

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
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof value);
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

TESGrass::TESGrass(GrassFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      data_(fields.data)
{
    set_form_type(kFormType);
}

GrassFields decode_grass(const std::uint8_t* payload, std::size_t size)
{
    GrassFields result;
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
                result.error = "GRAS OBND is shorter than 12 bytes";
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
            // MODL is the .nif path. MODT is the model's texture list, which TESModel::LoadModelData feeds separately;
            // reading it as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // ReadTypedData copies sizeof(GRASS_DATA) bytes; a shorter chunk cannot fill the block.
            if (field.payloadSize < sizeof(GrassData))
            {
                result.error = "GRAS DATA is shorter than 32 bytes";
                return result;
            }
            result.data.density = data[0x00];
            result.data.minSlope = data[0x01];
            result.data.maxSlope = data[0x02];
            result.data.unknown3 = data[0x03];
            result.data.unitsFromSurface = read_u16(data + 0x04);
            result.data.unknown6 = read_u16(data + 0x06);
            result.data.waterState = static_cast<GrassWaterState>(read_u32(data + 0x08));
            result.data.positionRange = read_f32(data + 0x0c);
            result.data.heightRange = read_f32(data + 0x10);
            result.data.wavePeriod = read_f32(data + 0x14);
            result.data.waveAmplitude = read_f32(data + 0x18);
            result.data.flags = data[0x1c];
            result.data.unknown1D[0] = data[0x1d];
            result.data.unknown1D[1] = data[0x1e];
            result.data.unknown1D[2] = data[0x1f];
        }
        // MODT and everything else are ignored, as the reference switch has no default case for them.
    }
    return result;
}

FormBase* construct_grass_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_grass(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESGrass(std::move(fields));
}

void register_grass_form()
{
    register_form_constructor(36, sizeof(TESGrass), &construct_grass_record);
}
