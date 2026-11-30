#include "tes_world_space.hpp"

#include <algorithm>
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

std::int32_t read_i32(const std::uint8_t* data) noexcept
{
    return static_cast<std::int32_t>(read_u32(data));
}

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    static_assert(sizeof(value) == sizeof(bits));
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

WorldSpaceFields decode_world_space(const std::uint8_t* payload, std::size_t size)
{
    WorldSpaceFields result;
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
        else if (tag == "DATA")
        {
            // Load reads a word when the chunk is four bytes and a single byte otherwise; both yield data[0], because
            // a little-endian 32-bit read truncated to a byte is the low byte.
            if (field.payloadSize < 1)
            {
                result.error = "WRLD DATA is empty";
                return result;
            }
            result.flags = data[0];
        }
        else if (tag == "CNAM" || tag == "INAM" || tag == "NAM2" || tag == "NAM3" || tag == "WNAM" ||
                 tag == "XEZN" || tag == "ZNAM")
        {
            if (field.payloadSize < 4)
            {
                result.error = "WRLD " + std::string(tag) + " is shorter than 4 bytes";
                return result;
            }
            const auto value = read_u32(data);
            if (tag == "CNAM")
                result.climate = value;
            else if (tag == "INAM")
                result.imageSpace = value;
            else if (tag == "NAM2")
                result.worldWater = value;
            else if (tag == "NAM3")
                result.lodWater = value;
            else if (tag == "WNAM")
            {
                // Load calls SetParent then writes 0xffff to the parent-use mask outright; a PNAM after it wins.
                result.parentWorld = value;
                result.parentUseFlags = 0xffff;
            }
            else if (tag == "XEZN")
                result.encounterZone = value;
            else
                result.music = value;
        }
        else if (tag == "NAM4")
        {
            if (field.payloadSize < 4)
            {
                result.error = "WRLD NAM4 is shorter than 4 bytes";
                return result;
            }
            result.lodWaterHeight = read_f32(data);
        }
        else if (tag == "PNAM")
        {
            if (field.payloadSize < 2)
            {
                result.error = "WRLD PNAM is shorter than 2 bytes";
                return result;
            }
            result.parentUseFlags = read_u16(data);
        }
        else if (tag == "DNAM")
        {
            if (field.payloadSize < 8)
            {
                result.error = "WRLD DNAM is shorter than 8 bytes";
                return result;
            }
            result.defaultLandHeight = read_f32(data);
            result.defaultWaterHeight = read_f32(data + 4);
        }
        else if (tag == "MNAM")
        {
            if (field.payloadSize < 16)
            {
                result.error = "WRLD MNAM is shorter than 16 bytes";
                return result;
            }
            result.mapData.useableX = read_i32(data);
            result.mapData.useableY = read_i32(data + 4);
            result.mapData.northWest.x = read_s16(data + 8);
            result.mapData.northWest.y = read_s16(data + 10);
            result.mapData.southEast.x = read_s16(data + 12);
            result.mapData.southEast.y = read_s16(data + 14);
        }
        else if (tag == "ONAM")
        {
            if (field.payloadSize < 12)
            {
                result.error = "WRLD ONAM is shorter than 12 bytes";
                return result;
            }
            result.mapOffset.scale = read_f32(data);
            result.mapOffset.x = read_f32(data + 4);
            result.mapOffset.y = read_f32(data + 8);
        }
        else if (tag == "NAM0" || tag == "NAM9")
        {
            if (field.payloadSize < 8)
            {
                result.error = "WRLD " + std::string(tag) + " is shorter than 8 bytes";
                return result;
            }
            const float x = read_f32(data);
            const float y = read_f32(data + 4);
            if (tag == "NAM0")
            {
                // BSMIN: duplicate NAM0 tags can only lower the stored minimum.
                result.bounds.minX = std::min(result.bounds.minX, x);
                result.bounds.minY = std::min(result.bounds.minY, y);
            }
            else
            {
                // BSMAX: duplicate NAM9 tags can only raise the stored maximum.
                result.bounds.maxX = std::max(result.bounds.maxX, x);
                result.bounds.maxY = std::max(result.bounds.maxY, y);
            }
            result.bounds.present = true;
        }
        else if (tag == "NNAM")
        {
            // Load only stores the canopy path when the chunk is non-empty.
            if (field.payloadSize > 0)
                result.canopyTexture = read_c_string(data, field.payloadSize);
        }
        else if (tag == "XNAM")
        {
            if (field.payloadSize > 0)
                result.waterNoiseTexture = read_c_string(data, field.payloadSize);
        }
        // OBND, ICON, MICO, IMPS/IMPF, NAMS and OFST are not stored here: they feed TESBoundObject, TESTexture, the
        // impact-swap table, the associated actor value and the per-file cell-offset map respectively.
    }
    return result;
}

TESWorldSpace::TESWorldSpace(WorldSpaceFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), flags_(fields.flags),
      climate_(fields.climate), imageSpace_(fields.imageSpace), worldWater_(fields.worldWater),
      lodWater_(fields.lodWater), lodWaterHeight_(fields.lodWaterHeight), parentWorld_(fields.parentWorld),
      parentUseFlags_(fields.parentUseFlags), defaultLandHeight_(fields.defaultLandHeight),
      defaultWaterHeight_(fields.defaultWaterHeight), mapData_(fields.mapData), mapOffset_(fields.mapOffset),
      bounds_(fields.bounds), encounterZone_(fields.encounterZone), music_(fields.music),
      canopyTexture_(std::move(fields.canopyTexture)), waterNoiseTexture_(std::move(fields.waterNoiseTexture))
{
    set_form_type(kFormType);
}

void TESWorldSpace::reset() noexcept
{
    editorId_.clear();
    fullName_.clear();
    flags_ = 0x01;
    climate_ = 0;
    imageSpace_ = 0;
    worldWater_ = 0;
    lodWater_ = 0;
    lodWaterHeight_ = 0.0f;
    parentWorld_ = 0;
    parentUseFlags_ = 0;
    defaultLandHeight_ = -2048.0f;
    defaultWaterHeight_ = 0.0f;
    mapData_ = WorldSpaceMapData{};
    mapOffset_ = WorldSpaceMapOffset{};
    bounds_ = WorldSpaceBounds{};
    encounterZone_ = 0;
    music_ = 0;
    canopyTexture_.clear();
    waterNoiseTexture_.clear();
}

void TESWorldSpace::assign(const WorldSpaceFields& fields)
{
    editorId_ = fields.editorId;
    fullName_ = fields.fullName;
    flags_ = fields.flags;
    climate_ = fields.climate;
    imageSpace_ = fields.imageSpace;
    worldWater_ = fields.worldWater;
    lodWater_ = fields.lodWater;
    lodWaterHeight_ = fields.lodWaterHeight;
    parentWorld_ = fields.parentWorld;
    parentUseFlags_ = fields.parentUseFlags;
    defaultLandHeight_ = fields.defaultLandHeight;
    defaultWaterHeight_ = fields.defaultWaterHeight;
    mapData_ = fields.mapData;
    mapOffset_ = fields.mapOffset;
    bounds_ = fields.bounds;
    encounterZone_ = fields.encounterZone;
    music_ = fields.music;
    canopyTexture_ = fields.canopyTexture;
    waterNoiseTexture_ = fields.waterNoiseTexture;
}

FormBase* construct_world_space_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_world_space(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESWorldSpace(std::move(fields));
}

void register_world_space_form()
{
    register_object_constructor(65, sizeof(TESWorldSpace), &construct_world_space_record);
}
