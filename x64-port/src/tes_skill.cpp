#include "tes_skill.hpp"

#include <array>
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

std::int32_t read_i32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    std::int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::int16_t read_s16(const std::uint8_t* data) noexcept
{
    const auto bits = static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
    return static_cast<std::int16_t>(bits);
}

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// TESFile::GetChunkData copies a chunk into a destination that ResetFormData has zeroed. A chunk shorter than the
// destination leaves the remaining bytes zero; an oversized chunk copies N-1 bytes and writes a NUL at byte N-1.
template <std::size_t N>
std::array<std::uint8_t, N> read_legacy_fixed_chunk(const std::uint8_t* data, std::size_t size) noexcept
{
    std::array<std::uint8_t, N> result{};
    if (size > N)
    {
        if constexpr (N > 1)
            std::memcpy(result.data(), data, N - 1);
        result[N - 1] = 0;
    }
    else if (size != 0)
    {
        std::memcpy(result.data(), data, size);
    }
    return result;
}

// EDID is read through GetChunkData(buffer, 0x200). Keep the 512-byte destination and its oversized-chunk behavior.
std::string read_editor_id(const std::uint8_t* data, std::size_t size)
{
    const auto buffer = read_legacy_fixed_chunk<SkillFields::kEditorIdBytes>(data, size);
    return read_c_string(buffer.data(), buffer.size());
}
} // namespace

const std::string& TESSkill::emptyString() noexcept
{
    static const std::string empty;
    return empty;
}

TESSkill::TESSkill(SkillFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), hasDescription_(fields.hasDescription),
      description_(std::move(fields.description)), icon_(std::move(fields.icon)), data_(fields.data),
      rankDescriptions_(std::move(fields.rankDescriptions))
{
    set_form_type(kFormType);
}

SkillFields decode_skill(const std::uint8_t* payload, std::size_t size)
{
    SkillFields result;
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
        const std::size_t chunk = field.payloadSize;

        if (tag == "EDID")
        {
            result.editorId = read_editor_id(data, chunk);
        }
        else if (tag == "OBND")
        {
            // readOBNDSubRecord -> TESBoundObject::LoadBoundData (0x0050e810) reads two int16[3] corners.
            const auto wire = read_legacy_fixed_chunk<SkillFields::kBoundDataBytes>(data, chunk);
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(wire.data() + axis * 2);
                result.bounds.max[axis] = read_s16(wire.data() + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "DESC")
        {
            // TESDescription::ReadDescriptionFromFile (0x00482d50) stores only the current plugin offset. The payload
            // decoder has no TESFile cursor, so it keeps the chunk bytes and a presence marker instead.
            result.hasDescription = true;
            result.description = read_c_string(data, chunk);
        }
        else if (tag == "ICON")
        {
            // TESTexture::ReadTextureData (0x0048e3d0) strips one leading '\'; an empty chunk clears the name.
            result.icon = read_c_string(data, chunk);
            if (!result.icon.empty() && result.icon.front() == '\\')
                result.icon.erase(0, 1);
        }
        else if (tag == "DATA")
        {
            // ReadTypedData(apFile, +0x2c, 0x14): five 32-bit words, endian-swapped by SKILL_DATA::Endian.
            const auto wire = read_legacy_fixed_chunk<SkillFields::kDataBytes>(data, chunk);
            result.data.skill = read_i32(wire.data());
            result.data.attribute = read_i32(wire.data() + 4);
            result.data.specialization = read_i32(wire.data() + 8);
            result.data.useValueFirst = read_f32(wire.data() + 12);
            result.data.useValueSecond = read_f32(wire.data() + 16);
        }
        else if (tag == "ANAM")
        {
            result.rankDescriptions[0] = read_c_string(data, chunk);
        }
        else if (tag == "JNAM")
        {
            result.rankDescriptions[1] = read_c_string(data, chunk);
        }
        else if (tag == "ENAM")
        {
            result.rankDescriptions[2] = read_c_string(data, chunk);
        }
        else if (tag == "MNAM")
        {
            result.rankDescriptions[3] = read_c_string(data, chunk);
        }
        // INDX is not a Load case (SaveForm writes it but never reads it back); other tags match the no-default switch.
    }
    return result;
}

FormBase* construct_skill_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_skill(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESSkill(std::move(fields));
}

void register_skill_form()
{
    register_form_constructor(TESSkill::kFormType, sizeof(TESSkill), &construct_skill_record);
}
