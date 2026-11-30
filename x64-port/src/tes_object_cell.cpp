#include "tes_object_cell.hpp"

#include <cstring>
#include <new>
#include <string_view>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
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

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

CellFields decode_cell(const std::uint8_t* payload, std::size_t size)
{
    CellFields result;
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
        else if (tag == "OBND")
        {
            if (field.payloadSize < 12)
            {
                result.error = "CELL OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                const auto low = static_cast<std::uint16_t>(data[axis * 2]) |
                                 (static_cast<std::uint16_t>(data[axis * 2 + 1]) << 8);
                const auto high = static_cast<std::uint16_t>(data[6 + axis * 2]) |
                                  (static_cast<std::uint16_t>(data[6 + axis * 2 + 1]) << 8);
                result.bounds.min[axis] = static_cast<std::int16_t>(low);
                result.bounds.max[axis] = static_cast<std::int16_t>(high);
            }
            result.bounds.present = true;
        }
        else if (tag == "DATA")
        {
            // TESObjectCELL::Load reads one byte. Bit 0 is interior; exteriors get bit 1 forced on (the water plane),
            // and bit 6 (0x40) is cleared unless the game is loading a save, which is not this path.
            if (field.payloadSize < 1)
            {
                result.error = "CELL DATA is empty";
                return result;
            }
            result.flags = data[0];
            result.interior = (result.flags & 0x01u) != 0;
            if (!result.interior)
                result.flags |= 0x02u;
            result.flags &= ~0x40u;
        }
        else if (tag == "XCLC")
        {
            // Interior cells ignore the grid: the reference gates XCLC on the exterior data block existing.
            // GetChunkData(exterior, 12) zero-fills the destination and copies min(chunk, 12), so an 8-byte chunk
            // keeps its coordinates and leaves the trailing flag zero.
            std::uint8_t block[12] = {};
            const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
            std::memcpy(block, data, copied);
            if (!result.interior)
            {
                result.gridX = read_i32(block);
                result.gridY = read_i32(block + 4);
                result.gridFlag = block[8];
            }
        }
        else if (tag == "XCLW")
        {
            if (field.payloadSize < 4)
            {
                result.error = "CELL XCLW is shorter than 4 bytes";
                return result;
            }
            result.waterHeight = read_f32(data);
        }
        else if (tag == "LTMP")
        {
            if (field.payloadSize >= 4)
                result.lightingTemplate = read_u32(data);
        }
        else if (tag == "LNAM")
        {
            if (field.payloadSize >= 4)
                result.lightingMask = read_u32(data);
        }
        else if (tag == "XNAM")
        {
            result.mapModel = read_c_string(data, field.payloadSize);
        }
        // XCLL (interior lighting, 44 bytes) and the ExtraDataList tags (XCCM, XCIM, XOWN, XEZN, XCAS, XCWT, ...) are
        // not cell fields in this build; they are skipped until their consumers exist.
    }
    return result;
}

TESObjectCELL::TESObjectCELL(CellFields fields)
    : fullName_(std::move(fields.fullName)), mapModel_(std::move(fields.mapModel)), bounds_(fields.bounds),
      flags_(fields.flags), interior_(fields.interior), gridX_(fields.gridX), gridY_(fields.gridY),
      gridFlag_(fields.gridFlag), waterHeight_(fields.waterHeight), lightingTemplate_(fields.lightingTemplate),
      lightingMask_(fields.lightingMask)
{
    set_form_type(57);
}

void TESObjectCELL::reset() noexcept
{
    fullName_.clear();
    mapModel_.clear();
    bounds_ = BoundVolume{};
    flags_ = 0;
    interior_ = false;
    gridX_ = gridY_ = 0;
    gridFlag_ = 0;
    waterHeight_ = std::numeric_limits<float>::max();
    lightingTemplate_ = 0;
    lightingMask_ = 0x9f;
}

void TESObjectCELL::assign(const CellFields& fields)
{
    fullName_ = fields.fullName;
    mapModel_ = fields.mapModel;
    bounds_ = fields.bounds;
    flags_ = fields.flags;
    interior_ = fields.interior;
    gridX_ = fields.gridX;
    gridY_ = fields.gridY;
    gridFlag_ = fields.gridFlag;
    waterHeight_ = fields.waterHeight;
    lightingTemplate_ = fields.lightingTemplate;
    lightingMask_ = fields.lightingMask;
}

FormBase* construct_cell_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_cell(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectCELL(std::move(fields));
}

void register_cell_form()
{
    register_object_constructor(57, sizeof(TESObjectCELL), &construct_cell_record);
}
