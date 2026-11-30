#include "tes_object_door.hpp"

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

// Load feeds every fixed-width tag to GetChunkData(&value); a chunk that cannot supply the value is malformed.
bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("DOOR ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

TESObjectDOOR::TESObjectDOOR(DoorFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), flags_(fields.flags), teleportDestination_(fields.teleportDestination),
      teleportTargets_(std::move(fields.teleportTargets)), destination_(fields.destination), script_(fields.script),
      openSound_(fields.openSound), closeSound_(fields.closeSound), loopingSound_(fields.loopingSound)
{
    set_form_type(kFormType);
}

DoorFields decode_door(const std::uint8_t* payload, std::size_t size)
{
    DoorFields result;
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
                result.error = "DOOR OBND is shorter than 12 bytes";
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
            // MODT is a texture list, MODD/MOSD are model flags and MODS the swap list; only MODL is a path.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FNAM")
        {
            if (field.payloadSize < 1)
            {
                result.error = "DOOR FNAM is empty";
                return result;
            }
            result.flags = data[0];
        }
        else if (tag == "TNAM")
        {
            // Repeatable: Load appends every TNAM to m_kRandomTeleportTargets, so the order and the count matter.
            FormId target = 0;
            if (!read_form_id(data, field.payloadSize, target, "TNAM", result.error))
                return result;
            if (result.teleportTargets.empty())
                result.teleportDestination = target;
            result.teleportTargets.push_back(target);
        }
        else if (tag == "DODT")
        {
            // 6 floats then a flag byte, then three padding bytes: see the layout note in the header.
            if (field.payloadSize < 28)
            {
                result.error = "DOOR DODT is shorter than 28 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.destination.position[axis] = read_f32(data + axis * 4);
                result.destination.rotation[axis] = read_f32(data + 12 + axis * 4);
            }
            result.destination.flags = data[24];
            result.destination.present = true;
        }
        else if (tag == "SCRI")
        {
            if (!read_form_id(data, field.payloadSize, result.script, "SCRI", result.error))
                return result;
        }
        else if (tag == "SNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.openSound, "SNAM", result.error))
                return result;
        }
        else if (tag == "ANAM")
        {
            if (!read_form_id(data, field.payloadSize, result.closeSound, "ANAM", result.error))
                return result;
        }
        else if (tag == "BNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.loopingSound, "BNAM", result.error))
                return result;
        }
        // MODT/MODD/MOSD/MODS are model data, not paths, and DEST/DSTD are skipped until the destruction component
        // exists. Everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_door_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_door(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectDOOR(std::move(fields));
}

void register_door_form()
{
    register_form_constructor(28, sizeof(TESObjectDOOR), &construct_door_record);
}
