#include "tes_object_eczn.hpp"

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
    const auto bits = read_u16(data);
    return bits <= 0x7fffu ? static_cast<std::int16_t>(bits)
                           : static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// The level/rank bytes are signed; avoid implementation-defined uint8_t -> int8_t narrowing for values above 0x7f.
std::int8_t read_s8(const std::uint8_t* data) noexcept
{
    return data[0] <= 0x7fu ? static_cast<std::int8_t>(data[0])
                            : static_cast<std::int8_t>(static_cast<std::int32_t>(data[0]) - 0x100);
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

BGSEncounterZone::BGSEncounterZone(EcznFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), owner_(fields.owner), rank_(fields.rank),
      minimumLevel_(fields.minimumLevel), maximumLevel_(fields.maximumLevel), flags_(fields.flags)
{
    set_form_type(kFormType);
}

EcznFields decode_eczn(const std::uint8_t* payload, std::size_t size)
{
    EcznFields result;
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
            // readOBNDSubRecord reads 12 bytes unconditionally; a shorter chunk is a malformed record, not a default.
            if (field.payloadSize < 12)
            {
                result.error = "ECZN OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "DATA")
        {
            // Load passes sizeof(EncounterZoneData) = 8 to GetChunkData. A short fixed-size block is malformed; an
            // oversized one yields its first 8 bytes (the block is fixed-width on disk).
            if (field.payloadSize < 8)
            {
                result.error = "ECZN DATA is shorter than 8 bytes";
                return result;
            }
            result.owner = read_u32(data);
            result.rank = read_s8(data + 4);
            result.minimumLevel = read_s8(data + 5);
            result.maximumLevel = read_s8(data + 6);
            result.flags = data[7];
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_eczn_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_eczn(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSEncounterZone(std::move(fields));
}

void register_eczn_form()
{
    register_form_constructor(BGSEncounterZone::kFormType, sizeof(BGSEncounterZone), &construct_eczn_record);
}
