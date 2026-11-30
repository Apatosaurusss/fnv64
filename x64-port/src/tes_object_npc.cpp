#include "tes_object_npc.hpp"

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

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

float read_f32(const std::uint8_t* data) noexcept
{
    float value = 0.0f;
    std::memcpy(&value, data, sizeof(value));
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

// Load reads these through GetChunkData(&value); a chunk that cannot supply the word is malformed.
bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("NPC ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}

// FGGS/FGGA/FGTS: the reference sets the matrix from chunkSize / 4; a chunk shorter than the retail block cannot fill
// the fixed array and is treated as malformed.
bool read_float_block(const std::uint8_t* data, std::size_t size, float* out, std::size_t count, const char* tag,
                      std::string& error)
{
    const std::size_t expectedBytes = count * sizeof(float);
    if (size < expectedBytes)
    {
        error = std::string("NPC ") + tag + " is shorter than " + std::to_string(expectedBytes) + " bytes";
        return false;
    }
    const std::size_t available = std::min(count, size / sizeof(float));
    for (std::size_t index = 0; index < available; ++index)
        std::memcpy(out + index, data + index * sizeof(float), sizeof(float));
    return true;
}

void parse_acbs(const std::uint8_t* data, NpcActorBaseData& out) noexcept
{
    out.flags = read_u32(data);
    out.fatigue = read_u16(data + 4);
    // +0x06 is cleared by the reference after loading and is not exposed.
    out.level = read_u16(data + 8);
    out.calcLevelMin = read_u16(data + 10);
    out.calcLevelMax = read_u16(data + 12);
    out.speedMultiplier = read_u16(data + 14);
    out.karma = read_f32(data + 16);
    out.disposition = read_u16(data + 20);
    out.templateFlags = read_u16(data + 22);
}
} // namespace

TESNPC::TESNPC(NpcFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), race_(fields.race),
      npcClass_(fields.npcClass), hair_(fields.hair), eyes_(fields.eyes), hairLength_(fields.hairLength),
      hairColor_(fields.hairColor), faceGen_(fields.faceGen), headParts_(std::move(fields.headParts)),
      acbs_(fields.acbs), actorBase_(fields.actorBase), lastRace_(fields.lastRace)
{
    set_form_type(kFormType);
}

NpcFields decode_npc(const std::uint8_t* payload, std::size_t size)
{
    NpcFields result;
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
        else if (tag == "RNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.race, "RNAM", result.error))
                return result;
        }
        else if (tag == "CNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.npcClass, "CNAM", result.error))
                return result;
        }
        else if (tag == "HNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.hair, "HNAM", result.error))
                return result;
        }
        else if (tag == "ENAM")
        {
            if (!read_form_id(data, field.payloadSize, result.eyes, "ENAM", result.error))
                return result;
        }
        else if (tag == "LNAM")
        {
            // Load clamps the stored length to [0, 1] after reading the float.
            if (field.payloadSize < 4)
            {
                result.error = "NPC LNAM is shorter than 4 bytes";
                return result;
            }
            float length = read_f32(data);
            if (length < 0.0f)
                length = 0.0f;
            else if (length > 1.0f)
                length = 1.0f;
            result.hairLength = length;
        }
        else if (tag == "HCLR")
        {
            if (field.payloadSize < 4)
            {
                result.error = "NPC HCLR is shorter than 4 bytes";
                return result;
            }
            result.hairColor = read_u32(data);
        }
        else if (tag == "FGGS")
        {
            if (!read_float_block(data, field.payloadSize, result.faceGen.geometrySymmetric.data(),
                                  kFaceGenGeometrySymmetricFloats, "FGGS", result.error))
                return result;
        }
        else if (tag == "FGGA")
        {
            if (!read_float_block(data, field.payloadSize, result.faceGen.geometryAsymmetric.data(),
                                  kFaceGenGeometryAsymmetricFloats, "FGGA", result.error))
                return result;
        }
        else if (tag == "FGTS")
        {
            if (!read_float_block(data, field.payloadSize, result.faceGen.textureSymmetric.data(),
                                  kFaceGenTextureSymmetricFloats, "FGTS", result.error))
                return result;
        }
        else if (tag == "PNAM")
        {
            // One FormID per chunk, appended in record order so the head-part list keeps its authored sequence.
            FormId part = 0;
            if (!read_form_id(data, field.payloadSize, part, "PNAM", result.error))
                return result;
            result.headParts.push_back(part);
        }
        else if (tag == "ACBS")
        {
            if (field.payloadSize < kAcbsBytes)
            {
                result.error = "NPC ACBS is shorter than 24 bytes";
                return result;
            }
            std::memcpy(result.acbs.data(), data, kAcbsBytes);
            parse_acbs(data, result.actorBase);
        }
        else if (tag == "FNAM")
        {
            if (field.payloadSize < 2)
            {
                result.error = "NPC FNAM is shorter than 2 bytes";
                return result;
            }
            result.lastRace = read_u16(data);
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_npc_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_npc(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESNPC(std::move(fields));
}

void register_npc_form()
{
    register_form_constructor(42, sizeof(TESNPC), &construct_npc_record);
}
