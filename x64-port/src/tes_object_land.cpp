#include "tes_object_land.hpp"

#include <cmath>
#include <cstring>
#include <limits>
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

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    static_assert(sizeof(value) == sizeof(bits));
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

int read_i8(const std::uint8_t* data) noexcept
{
    return data[0] < 0x80u ? static_cast<int>(data[0]) : static_cast<int>(data[0]) - 0x100;
}

// VHGT: a float base then 33x33 signed deltas. Each row's running sum starts from that row's first
// sample; the reference rewrites fRowStart after index i with afHeights[i - 32].
inline float to_units(float height) noexcept
{
    const auto truncated = static_cast<std::int32_t>(std::trunc(height));
    return static_cast<float>(static_cast<std::int64_t>(truncated) * 8);
}

// The same arithmetic order as the reference decode, so lazy heights are bit-identical.
template <class Emit>
void walk_heights(const std::uint8_t* raw, Emit&& emit)
{
    float rowStart = read_f32(raw);
    float rowFirst = 0.0f;
    for (std::size_t i = 0; i < LandFields::kVertexCount; ++i)
    {
        const float height = rowStart + static_cast<float>(read_i8(raw + 4 + i));
        if (i % LandFields::kGridSize == 0)
            rowFirst = height;
        emit(i, height);
        rowStart = ((i + 1) % LandFields::kGridSize == 0) ? rowFirst : height;
    }
}
} // namespace

float LandFields::height_at(std::size_t index) const noexcept
{
    const std::size_t row = index / kGridSize;
    const std::size_t column = index % kGridSize;
    float height = read_f32(vhgt);
    for (std::size_t k = 0; k <= row; ++k)
        height += static_cast<float>(read_i8(vhgt + 4 + k * kGridSize));
    for (std::size_t k = 1; k <= column; ++k)
        height += static_cast<float>(read_i8(vhgt + 4 + row * kGridSize + k));
    return to_units(height) - heightOffset;
}

void LandFields::materialise_heights(float* out) const noexcept
{
    walk_heights(vhgt, [this, out](std::size_t index, float height) {
        out[index] = to_units(height) - heightOffset;
    });
}

float LandFields::normal_at(std::size_t index, std::size_t component) const noexcept
{
    constexpr float kScale = 1.0f / 127.0f;
    const std::uint8_t* sample = vnml + index * 3;
    float x = static_cast<float>(read_i8(sample)) * kScale;
    float y = static_cast<float>(read_i8(sample + 1)) * kScale;
    float z = static_cast<float>(read_i8(sample + 2)) * kScale;
    const float length = std::sqrt(x * x + y * y + z * z);
    if (length > 0.0f)
    {
        x /= length;
        y /= length;
        z /= length;
    }
    return component == 0 ? x : component == 1 ? y : z;
}

float LandFields::colour_at(std::size_t index, std::size_t component) const noexcept
{
    constexpr float kScale = 1.0f / 255.0f;
    return static_cast<float>(vclr[index * 3 + component]) * kScale;
}

void LandFields::materialise_normals(float (*out)[3]) const noexcept
{
    for (std::size_t i = 0; i < kVertexCount; ++i)
        for (std::size_t c = 0; c < 3; ++c)
            out[i][c] = normal_at(i, c);
}

void LandFields::materialise_colours(float (*out)[3]) const noexcept
{
    for (std::size_t i = 0; i < kVertexCount; ++i)
        for (std::size_t c = 0; c < 3; ++c)
            out[i][c] = colour_at(i, c);
}

void LandFields::quadrant_heights(std::uint8_t quadrant,
                                  float (&out)[kQuadrantSide][kQuadrantSide]) const noexcept
{
    const std::size_t firstRow = (quadrant & 2u) ? 16u : 0u;
    const std::size_t firstColumn = (quadrant & 1u) ? 16u : 0u;
    for (std::size_t row = 0; row < kQuadrantSide; ++row)
        for (std::size_t column = 0; column < kQuadrantSide; ++column)
            out[row][column] = height_at(firstRow + row, firstColumn + column);
}

LandFields decode_land(const std::uint8_t* payload, std::size_t size)
{
    LandFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // DATA first, so the block flags apply regardless of where DATA sits in the record.
    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        if (tag == "DATA")
        {
            if (field.payloadSize < 4)
            {
                result.error = "LAND DATA is shorter than 4 bytes";
                return result;
            }
            result.flags = read_u32(payload + field.payloadOffset);
        }
    }

    // ATXT selects the quadrant/layer that following VTXT entries modify.
    int lastQuadrant = -1;
    int lastLayer = -1;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "VHGT")
        {
            if ((result.flags & 0x01u) == 0)
                continue;
            if (field.payloadSize < LandFields::kVhgtSize)
            {
                result.error = "LAND VHGT is shorter than 1096 bytes";
                return result;
            }
            std::memcpy(result.vhgt, data, LandFields::kVhgtSize);
            // Extents come from the pre-centred values, with the reference's if/else-if order.
            float minimum = std::numeric_limits<float>::max();
            float maximum = std::numeric_limits<float>::lowest();
            walk_heights(result.vhgt, [&](std::size_t, float height) {
                const float z = to_units(height);
                if (z < minimum)
                    minimum = z;
                else if (z > maximum)
                    maximum = z;
            });
            result.heightOffset = (minimum + maximum) * 0.5f;
        }
        else if (tag == "VNML")
        {
            if ((result.flags & 0x01u) == 0)
                continue;
            if (field.payloadSize < LandFields::kNormalBytes)
            {
                result.error = "LAND VNML is shorter than 3267 bytes";
                return result;
            }
            std::memcpy(result.vnml, data, LandFields::kNormalBytes);
        }
        else if (tag == "VCLR")
        {
            if ((result.flags & 0x02u) == 0)
                continue;
            if (field.payloadSize < LandFields::kColourBytes)
            {
                result.error = "LAND VCLR is shorter than 3267 bytes";
                return result;
            }
            std::memcpy(result.vclr, data, LandFields::kColourBytes);
        }
        else if (tag == "BTXT")
        {
            if ((result.flags & 0x04u) == 0)
                continue;
            if (field.payloadSize < LandFields::kTextureBytes)
            {
                result.error = "LAND BTXT is shorter than 8 bytes";
                return result;
            }
            LandBaseTexture texture;
            texture.texture = read_u32(data);
            texture.quadrant = data[4];
            texture.layer = read_u16(data + 6);
            result.baseTextures.push_back(texture);
        }
        else if (tag == "ATXT")
        {
            if ((result.flags & 0x04u) == 0)
                continue;
            if (field.payloadSize < LandFields::kTextureBytes)
            {
                result.error = "LAND ATXT is shorter than 8 bytes";
                return result;
            }
            LandAdditionalTexture texture;
            texture.texture = read_u32(data);
            texture.quadrant = data[4];
            texture.layer = read_u16(data + 6);
            result.additionalTextures.push_back(texture);
            lastQuadrant = texture.quadrant;
            lastLayer = texture.layer;
        }
        else if (tag == "VTXT")
        {
            if ((result.flags & 0x04u) == 0)
                continue;
            if (lastQuadrant >= 0 && lastLayer >= 0)
            {
                if (field.payloadSize % LandFields::kTextureBytes != 0)
                {
                    result.error = "LAND VTXT size is not a multiple of 8 bytes";
                    return result;
                }
                for (std::size_t offset = 0; offset < field.payloadSize;
                     offset += LandFields::kTextureBytes)
                {
                    LandVertexTexture texture;
                    texture.quadrant = static_cast<std::uint8_t>(lastQuadrant);
                    texture.layer = static_cast<std::uint16_t>(lastLayer);
                    texture.position = read_u16(data + offset);
                    // Bytes 2-3 are padding. An opacity above 1 is a percentage.
                    texture.opacity = read_f32(data + offset + 4);
                    if (texture.opacity > 1.0f)
                        texture.opacity /= 100.0f;
                    result.vertexTextures.push_back(texture);
                }
            }
            lastQuadrant = -1;
            lastLayer = -1;
        }
        // DATA was handled above. Unknown tags (EDID, MPCD, ...) are skipped, as the reference has no
        // default case.
    }
    return result;
}

TESObjectLAND::TESObjectLAND(LandFields fields) : fields_(std::move(fields))
{
    set_form_type(kFormType);
}

void TESObjectLAND::reset() noexcept
{
    fields_.flags = 0;
    fields_.heightOffset = 0.0f;
    std::memset(fields_.vhgt, 0, sizeof(fields_.vhgt));
    std::memset(fields_.vnml, 0, sizeof(fields_.vnml));
    std::memset(fields_.vclr, 0, sizeof(fields_.vclr));
    fields_.baseTextures.clear();
    fields_.additionalTextures.clear();
    fields_.vertexTextures.clear();
    fields_.error.clear();
}

void TESObjectLAND::assign(const LandFields& fields)
{
    fields_ = fields;
}

FormBase* construct_land_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_land(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectLAND(std::move(fields));
}

void register_land_form()
{
    register_object_constructor(66, sizeof(TESObjectLAND), &construct_land_record);
}
