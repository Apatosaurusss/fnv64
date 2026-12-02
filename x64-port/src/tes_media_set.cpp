#include "tes_media_set.hpp"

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

float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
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

// GetChunkData/ReadTypedData copy min(chunk, width) bytes into a zeroed destination, so a short fixed chunk leaves the
// missing tail zero. A longer chunk is truncated to the field width.
std::uint32_t padded_u32(const std::uint8_t* data, std::uint32_t size) noexcept
{
    std::uint8_t word[sizeof(std::uint32_t)] = {};
    const std::size_t copied = size < sizeof(word) ? size : sizeof(word);
    if (copied)
        std::memcpy(word, data, copied);
    return read_u32(word);
}

float padded_f32(const std::uint8_t* data, std::uint32_t size) noexcept
{
    std::uint8_t word[sizeof(float)] = {};
    const std::size_t copied = size < sizeof(word) ? size : sizeof(word);
    if (copied)
        std::memcpy(word, data, copied);
    return read_f32(word);
}

// Load skips a zero-length NAM2..NAM7 chunk entirely, leaving MediaSetEntry::Reset's empty name. A non-empty chunk is
// the relative music path and Load prepends the literal "Data\Music\".
std::string media_layer_name(const std::uint8_t* data, std::uint32_t size)
{
    if (size == 0)
        return {};
    return std::string("Data\\Music\\") + read_c_string(data, size);
}

constexpr std::array<std::string_view, kMediaSetLayerCount> kLayerNameTags = {
    "NAM2", "NAM3", "NAM4", "NAM5", "NAM6", "NAM7"};
constexpr std::array<std::string_view, kMediaSetLayerCount> kAttenuationTags = {
    "NAM8", "NAM9", "NAM0", "ANAM", "BNAM", "CNAM"};
constexpr std::array<std::string_view, kMediaSetLayerCount> kPercentTags = {
    "JNAM", "KNAM", "LNAM", "MNAM", "NNAM", "ONAM"};

template <std::size_t N>
bool tag_slot(const std::array<std::string_view, N>& tags, std::string_view tag, std::size_t& slot) noexcept
{
    for (std::size_t index = 0; index < N; ++index)
    {
        if (tags[index] == tag)
        {
            slot = index;
            return true;
        }
    }
    return false;
}
} // namespace

MediaSet::MediaSet(MediaSetFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), type_(fields.type),
      layers_(std::move(fields.layers)), enableFlags_(fields.enableFlags), floatOne_(fields.floatOne),
      floatTwo_(fields.floatTwo), floatThree_(fields.floatThree), floatFour_(fields.floatFour),
      sounds_(fields.sounds)
{
    set_form_type(kFormType);
}

MediaSetFields decode_media_set(const std::uint8_t* payload, std::size_t size)
{
    MediaSetFields result;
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
        std::size_t slot = 0;

        if (tag == "EDID")
        {
            // SetEditorID_AtRuntime reads a C string; Load allocates the chunk size and asks for up to 0x200 bytes.
            // The port decodes the whole chunk, as the other record readers do.
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "OBND")
        {
            // TESForm::readOBNDSubRecord consumes 12 bytes. MediaSet has no bound-data component, so the value has
            // nowhere to go; the tag is accepted and dropped, and framing has already been checked by the index.
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "NAM1")
        {
            // Exactly 4 bytes, cast to MEDIASETTYPE. A short chunk zero-fills the missing bytes.
            result.type = static_cast<MediaSetType>(padded_u32(data, field.payloadSize));
        }
        else if (tag_slot(kLayerNameTags, tag, slot))
        {
            // NAM2..NAM7: variable-width relative music path, stored with Load's "Data\Music\" prefix.
            result.layers[slot].name = media_layer_name(data, field.payloadSize);
        }
        else if (tag_slot(kAttenuationTags, tag, slot))
        {
            // NAM8/NAM9/NAM0/ANAM/BNAM/CNAM: one 4-byte float per layer, pMLOne..pMLSix.
            result.layers[slot].attenuation = padded_f32(data, field.payloadSize);
        }
        else if (tag_slot(kPercentTags, tag, slot))
        {
            // JNAM/KNAM/LNAM/MNAM/NNAM/ONAM: one 4-byte float per layer, pMLOne..pMLSix.
            result.layers[slot].percent = padded_f32(data, field.payloadSize);
        }
        else if (tag == "PNAM")
        {
            // ReadTypedData(&cEnableFlags, 1): one byte, zero-filled when the chunk is empty.
            std::uint8_t word[1] = {};
            if (field.payloadSize)
                word[0] = data[0];
            result.enableFlags = word[0];
        }
        else if (tag == "DNAM")
        {
            result.floatOne = padded_f32(data, field.payloadSize);
        }
        else if (tag == "ENAM")
        {
            result.floatTwo = padded_f32(data, field.payloadSize);
        }
        else if (tag == "FNAM")
        {
            result.floatThree = padded_f32(data, field.payloadSize);
        }
        else if (tag == "GNAM")
        {
            result.floatFour = padded_f32(data, field.payloadSize);
        }
        else if (tag == "HNAM")
        {
            // Slot 0 is the reference's pSoundOne.
            result.sounds[0] = padded_u32(data, field.payloadSize);
        }
        else if (tag == "INAM")
        {
            // Slot 1 is the reference's pSoundTwo. The two links keep HNAM-before-INAM slot order.
            result.sounds[1] = padded_u32(data, field.payloadSize);
        }
        // Everything else is ignored, as Load has no default case. That includes the zero-length DATA chunk that
        // retail MSET records carry: the switch has no DATA case, so there is no fixed block to decode.
    }
    return result;
}

FormBase* construct_media_set_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_media_set(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) MediaSet(std::move(fields));
}

void register_media_set_form()
{
    static_assert(MediaSet::kFormType == 111, "MSET is factory type 111");
    register_form_constructor(111, sizeof(MediaSet), &construct_media_set_record);
}
