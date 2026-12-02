#include "tes_music_type.hpp"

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

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

BGSMusicType::BGSMusicType(MusicTypeFields fields)
    : editorId_(std::move(fields.editorId)), soundFile_(std::move(fields.soundFile)),
      attenuation_(fields.attenuation)
{
    set_form_type(kFormType);
}

MusicTypeFields decode_music_type(const std::uint8_t* payload, std::size_t size)
{
    MusicTypeFields result;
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
            // BGSMusicType inherits TESForm, whose OBND reader consumes 12 bytes; the object has no bound component,
            // so only the chunk width is checked.
            if (field.payloadSize < 12)
            {
                result.error = "MUSC OBND is shorter than 12 bytes";
                return result;
            }
        }
        else if (tag == "FNAM")
        {
            result.soundFile = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ANAM")
        {
            // Load calls GetChunkData(&fAttenuation) through a zeroed float. A short chunk copies what it has and
            // leaves the tail zero; a long one is truncated to the 4-byte word.
            std::uint8_t word[sizeof(float)] = {};
            const std::size_t copied = field.payloadSize < sizeof(word) ? field.payloadSize : sizeof(word);
            std::memcpy(word, data, copied);
            result.attenuation = read_f32(word);
        }
        // Unknown tags are ignored, as the reference switch has no default case. That includes the MediaSet
        // flags/times (PNAM/DNAM/ENAM) that do not exist on a MUSC record.
    }
    return result;
}

FormBase* construct_music_type_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_music_type(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSMusicType(std::move(fields));
}

void register_music_type_form()
{
    register_form_constructor(BGSMusicType::kFormType, sizeof(BGSMusicType), &construct_music_type_record);
}
