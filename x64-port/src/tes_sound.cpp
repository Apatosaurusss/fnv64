#include "tes_sound.hpp"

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

// The SNDD prefix is everything up to frequencyVariance: 0x24 bytes (TESSound::Load reads offsetof(frequencyVariance)).
constexpr std::size_t kSnddBytes = 0x24;
// The legacy SNDX header, TESSound__SOUND_DATA2.
constexpr std::size_t kSndxBytes = 12;
} // namespace

TESSound::TESSound(SoundFields fields)
    : editorId_(std::move(fields.editorId)), soundFile_(std::move(fields.soundFile)), bounds_(fields.bounds),
      data_(fields.data)
{
    set_form_type(kFormType);
}

SoundFields decode_sound(const std::uint8_t* payload, std::size_t size)
{
    SoundFields result;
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
                result.error = "SOUN OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "FNAM")
        {
            result.soundFile = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SNDD")
        {
            // SNDD carries the 36-byte prefix only; the trailing frequencyVariance byte belongs to RNAM.
            if (field.payloadSize < kSnddBytes)
            {
                result.error = "SOUN SNDD is shorter than 36 bytes";
                return result;
            }
            auto& sound = result.data;
            sound.minAttenuation = data[0x00];
            sound.maxAttenuation = data[0x01];
            sound.frequencyAdjustment = static_cast<std::int8_t>(data[0x02]);
            sound.unused = data[0x03];
            sound.soundFlags = read_u32(data + 0x04);
            sound.staticAttenuation = read_u16(data + 0x08);
            sound.stopTime = read_u16(data + 0x0a);
            for (int point = 0; point < 5; ++point)
                sound.attenuationCurve[point] = read_u16(data + 0x0c + point * 2);
            sound.reverbAttenuation = read_u16(data + 0x16);
            sound.priority = read_u32(data + 0x18);
            sound.unknown1c = read_u32(data + 0x1c);
            sound.unknown20 = read_u32(data + 0x20);
        }
        else if (tag == "SNDX")
        {
            // Legacy 12-byte header; Load maps a subset of it over the data block (m_ucUnused is not copied).
            if (field.payloadSize < kSndxBytes)
            {
                result.error = "SOUN SNDX is shorter than 12 bytes";
                return result;
            }
            auto& sound = result.data;
            sound.minAttenuation = data[0x00];
            sound.maxAttenuation = data[0x01];
            sound.frequencyAdjustment = static_cast<std::int8_t>(data[0x02]);
            sound.soundFlags = read_u32(data + 0x04);
            sound.staticAttenuation = read_u16(data + 0x08);
            sound.stopTime = read_u16(data + 0x0a);
        }
        else if (tag == "ANAM")
        {
            if (field.payloadSize < 10)
            {
                result.error = "SOUN ANAM is shorter than 10 bytes";
                return result;
            }
            for (int point = 0; point < 5; ++point)
                result.data.attenuationCurve[point] = read_u16(data + point * 2);
            // The engine rewrites the old linear 100/75/50/25/0 curve to the 100/50/20/5/0 curve it uses now.
            if (result.data.attenuationCurve[0] == 100 && result.data.attenuationCurve[1] == 75 &&
                result.data.attenuationCurve[2] == 50 && result.data.attenuationCurve[3] == 25 &&
                result.data.attenuationCurve[4] == 0)
            {
                result.data.attenuationCurve[0] = 100;
                result.data.attenuationCurve[1] = 50;
                result.data.attenuationCurve[2] = 20;
                result.data.attenuationCurve[3] = 5;
                result.data.attenuationCurve[4] = 0;
            }
        }
        else if (tag == "GNAM")
        {
            if (field.payloadSize < 2)
            {
                result.error = "SOUN GNAM is shorter than 2 bytes";
                return result;
            }
            result.data.reverbAttenuation = read_u16(data);
        }
        else if (tag == "HNAM")
        {
            if (field.payloadSize < 4)
            {
                result.error = "SOUN HNAM is shorter than 4 bytes";
                return result;
            }
            result.data.priority = read_u32(data);
        }
        else if (tag == "RNAM")
        {
            if (field.payloadSize < 1)
            {
                result.error = "SOUN RNAM is empty";
                return result;
            }
            // The sound flag is the block's last byte; the union in include/TESSound.h aliases it with frequencyVariance.
            result.data.frequencyVariance = static_cast<std::int8_t>(data[0]);
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_sound_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_sound(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESSound(std::move(fields));
}

void register_sound_form()
{
    register_form_constructor(13, sizeof(TESSound), &construct_sound_record);
}
