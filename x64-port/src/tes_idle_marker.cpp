#include "tes_idle_marker.hpp"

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

bool require_size(IdleMarkerFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("IDLM ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

BGSIdleMarker::BGSIdleMarker(IdleMarkerFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), idleFlags_(fields.idleFlags),
      idleCount_(fields.idleCount), idleLinks_(std::move(fields.idleLinks)), timer_(fields.timer)
{
    set_form_type(kFormType);
}

IdleMarkerFields decode_idle_marker(const std::uint8_t* payload, std::size_t size)
{
    IdleMarkerFields result;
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
            if (!require_size(result, "OBND", field.payloadSize, 12))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "IDLF")
        {
            // GetChunkData(&cIdleFlags, 1) reads exactly one byte.
            if (!require_size(result, "IDLF", field.payloadSize, 1))
                return result;
            result.idleFlags = data[0];
        }
        else if (tag == "IDLC")
        {
            // One byte when the chunk is one byte, otherwise a dword truncated to a byte. The reference then allocates
            // cIdleCount zeroed slots, so a record with IDLC and no IDLA still has zero links.
            std::uint32_t count = 0;
            if (field.payloadSize == 1)
            {
                count = data[0];
            }
            else
            {
                if (!require_size(result, "IDLC", field.payloadSize, 4))
                    return result;
                count = read_u32(data);
            }
            result.idleCount = static_cast<std::uint8_t>(count);
            result.idleLinks.assign(static_cast<std::size_t>(result.idleCount), 0);
        }
        else if (tag == "IDLA")
        {
            // The reference only reads the array when the collection exists (IDLC seen, count non-zero) and the chunk
            // is exactly cIdleCount * 4 bytes; any other size leaves the zeroed slots untouched. That guard is part of
            // the switch, so a mismatched IDLA is ignored here rather than rejected.
            const std::size_t count = result.idleCount;
            const std::size_t expected = count * sizeof(FormId);
            if (count != 0 && field.payloadSize == expected)
            {
                for (std::size_t i = 0; i < count; ++i)
                    result.idleLinks[i] = read_u32(data + i * sizeof(FormId));
            }
        }
        else if (tag == "IDLT")
        {
            // fTimerCheckForIdle is a float read through a dword, so the bit pattern is what the record stores.
            if (!require_size(result, "IDLT", field.payloadSize, 4))
                return result;
            const std::uint32_t bits = read_u32(data);
            std::memcpy(&result.timer, &bits, sizeof(result.timer));
        }
        else if (tag == "PTDT")
        {
            // A 16-byte ChunkPayload16 copied into a temporary wrapper; the reference keeps nothing on the marker, so
            // only the width is checked here.
            if (!require_size(result, "PTDT", field.payloadSize, 16))
                return result;
        }
        // Everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_idle_marker_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_idle_marker(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSIdleMarker(std::move(fields));
}

void register_idle_marker_form()
{
    register_form_constructor(48, sizeof(BGSIdleMarker), &construct_idle_marker_record);
}
