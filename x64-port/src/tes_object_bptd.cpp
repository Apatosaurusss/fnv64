#include "tes_object_bptd.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Byte 7 of BPND is a signed actor-value index; avoid implementation-defined uint8_t -> int8_t narrowing above 0x7f.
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

BGSBodyPartData::BGSBodyPartData(BptdFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), fullName_(std::move(fields.fullName)),
      bodyParts_(std::move(fields.bodyParts))
{
    set_form_type(kFormType);
}

const BodyPartFields* BGSBodyPartData::body_part(std::size_t index) const noexcept
{
    return index < bodyParts_.size() ? &bodyParts_[index] : nullptr;
}

BptdFields decode_bptd(const std::uint8_t* payload, std::size_t size)
{
    BptdFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // BPTN opens a part and BPND closes it. The names between them (BPNN/BPNT/BPNI) and the trailing NAM1/NAM4/NAM5
    // are part data the port does not retain yet.
    bool partOpen = false;
    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MODL")
        {
            // MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the count-prefixed
            // texture-swap list (TESModel::LoadModelData). Only MODL is a path, so none of the others may overwrite it.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FULL")
        {
            // BPTD does not carry TESFullName in the reference, but the port's record type exposes a full name; a
            // record that supplies it is accepted and retail records leave it empty.
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "BPTN")
        {
            BodyPartFields part;
            part.partName = read_c_string(data, field.payloadSize);
            result.bodyParts.push_back(std::move(part));
            partOpen = true;
        }
        else if (tag == "BPND")
        {
            // The unnamed-part form starts at BPNN and has no BPTN; keep the slot with an empty name.
            if (!partOpen)
            {
                result.bodyParts.emplace_back();
                partOpen = true;
            }

            // BGSBodyPart::Load passes GetChunkData(&Data, 0x54) a fixed-size 84-byte block. A shorter chunk cannot
            // supply it and is a malformed record rather than a default.
            if (field.payloadSize < 84)
            {
                result.error = "BPTD BPND is shorter than 84 bytes";
                return result;
            }

            BodyPartFields& part = result.bodyParts.back();
            part.damageMultiplier = read_f32(data);           // +0x00
            part.flags = data[4];                             // +0x04
            part.partType = data[5];                          // +0x05
            part.healthPercent = data[8];                     // +0x08; +0x06 is part ID
            part.actorValue = read_s8(data + 7);              // +0x07
            part.explosionChance = read_f32(data + 20);       // +0x14; +0x09 is to-hit chance
            part.debrisScale = read_f32(data + 24);           // +0x18
            partOpen = false;
        }
        // OBND, BPNN/BPNT/BPNI, NAM1/NAM4/NAM5, RAGA and everything else are ignored, as the reference switch has no
        // default case for them here.
    }
    return result;
}

FormBase* construct_bptd_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_bptd(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSBodyPartData(std::move(fields));
}

void register_bptd_form()
{
    register_form_constructor(87, sizeof(BGSBodyPartData), &construct_bptd_record);
}
