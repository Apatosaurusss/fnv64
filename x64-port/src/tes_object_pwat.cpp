#include "tes_object_pwat.hpp"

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
} // namespace

BGSPlaceableWater::BGSPlaceableWater(PwatFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      water_(fields.water), flags_(fields.flags)
{
    set_form_type(kFormType);
}

PwatFields decode_pwat(const std::uint8_t* payload, std::size_t size)
{
    PwatFields result;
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
                result.error = "PWAT OBND is shorter than 12 bytes";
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
            // MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the count-prefixed
            // texture-swap list (TESModel::LoadModelData). Reading any of those as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Load reads eight bytes into a zeroed PlaceableWaterData, then keeps only m_pOwningWater (the second
            // word). The first word is discarded and the flags are rebuilt with the seven defaults of Load's DATA case.
            if (field.payloadSize < 8)
            {
                result.error = "PWAT DATA is shorter than 8 bytes";
                return result;
            }
            result.water = read_u32(data + 4);
            result.flags = kPwatDataFlags;
        }
        else if (tag == "DNAM")
        {
            // GetChunkData(&Data, 8): flags at +0, m_pOwningWater at +4, both replacing the current values. The
            // reference also clears automatic water when the form version is below 9, which a bare payload cannot show.
            if (field.payloadSize < 8)
            {
                result.error = "PWAT DNAM is shorter than 8 bytes";
                return result;
            }
            result.flags = read_u32(data);
            result.water = read_u32(data + 4);
        }
        // MODT is skipped with the other model textures; everything else is ignored because the reference switch has no
        // default case.
    }
    return result;
}

FormBase* construct_pwat_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_pwat(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSPlaceableWater(std::move(fields));
}

void register_pwat_form()
{
    register_form_constructor(35, sizeof(BGSPlaceableWater), &construct_pwat_record);
}
