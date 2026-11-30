#include "tes_object_addn.hpp"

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
bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("ADDN ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

BGSAddonNode::BGSAddonNode(AddnFields fields)
    : model_(std::move(fields.model)), bounds_(fields.bounds), nodeIndex_(fields.nodeIndex), sound_(fields.sound),
      addonNodeIndex_(fields.addonNodeIndex), entryTypeFlags_(fields.entryTypeFlags),
      masterParticleSystem_(fields.masterParticleSystem)
{
    set_form_type(kFormType);
}

AddnFields decode_addn(const std::uint8_t* payload, std::size_t size)
{
    AddnFields result;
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
                result.error = "ADDN OBND is shorter than 12 bytes";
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
            // MODD/MOSD/MODT/MODS go to TESModel::LoadModelData in the reference and are skipped here, so a model path
            // is never overwritten by a texture list, a one-byte model flag or a texture-swap list.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Load copies iIndex straight out of the chunk; the constructor's -1 survives when DATA is absent.
            if (field.payloadSize < 4)
            {
                result.error = "ADDN DATA is shorter than 4 bytes";
                return result;
            }
            result.nodeIndex = static_cast<std::int32_t>(read_u32(data));
        }
        else if (tag == "SNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.sound, "SNAM", result.error))
                return result;
        }
        else if (tag == "DNAM")
        {
            // AddonData: uint16 addon-node index, then the entry-type byte whose bit 0 marks a master particle system;
            // the fourth byte is padding. IsMasterParticleSystem (0x00448bf0) tests exactly that bit.
            if (field.payloadSize < 4)
            {
                result.error = "ADDN DNAM is shorter than 4 bytes";
                return result;
            }
            result.addonNodeIndex = read_u16(data);
            result.entryTypeFlags = data[2];
        }
        // MODD/MOSD/MODT/MODS and everything else are ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_addn_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_addn(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSAddonNode(std::move(fields));
}

void register_addn_form()
{
    register_form_constructor(88, sizeof(BGSAddonNode), &construct_addn_record);
}
