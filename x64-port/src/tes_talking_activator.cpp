#include "tes_talking_activator.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_voice_type.hpp"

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

// Load reads these through GetChunkData(&value) with the destination initialized to zero: a short chunk copies only the
// bytes it holds, leaving the tail zero, and a long one is truncated to the four-byte word.
std::uint32_t read_form_id_zero_filled(const std::uint8_t* data, std::size_t size) noexcept
{
    std::uint8_t word[4] = {};
    const std::size_t copied = size < sizeof(word) ? size : sizeof(word);
    std::memcpy(word, data, copied);
    return read_u32(word);
}
} // namespace

BGSTalkingActivator::BGSTalkingActivator(TalkingActivatorFields fields)
    : model_(std::move(fields.model)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      script_(fields.script), loopingSound_(fields.loopingSound), radioTemplate_(fields.radioTemplate),
      voiceType_(fields.voiceType)
{
    set_form_type(kFormType);
}

bool BGSTalkingActivator::resolve_voice_type_reference(const FormRegistry& registry)
{
    if (voiceType_ != 0 && registry.find_as<BGSVoiceType>(voiceType_) == nullptr)
    {
        voiceType_ = 0;
        return true;
    }
    return false;
}

TalkingActivatorFields decode_talking_activator(const std::uint8_t* payload, std::size_t size)
{
    TalkingActivatorFields result;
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
                result.error = "TACT OBND is shorter than 12 bytes";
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
        else if (tag == "SCRI")
        {
            result.script = read_form_id_zero_filled(data, field.payloadSize);
        }
        else if (tag == "SNAM")
        {
            // SetLoopingSound: m_pSoundEffect at +0x74, the talking sound.
            result.loopingSound = read_form_id_zero_filled(data, field.payloadSize);
        }
        else if (tag == "INAM")
        {
            // SetRadioTemplate: pRadioTemplate at +0x7c.
            result.radioTemplate = read_form_id_zero_filled(data, field.payloadSize);
        }
        else if (tag == "VNAM")
        {
            // SetVoiceType: BGSTalkingActivator::pVoiceType at +0x94, the field TACT adds over ACTI.
            result.voiceType = read_form_id_zero_filled(data, field.payloadSize);
        }
        // DEST/DSTD are skipped until BGSDestructibleObjectForm is ported. WNAM, RNAM and XATO are ACTI-only tags and
        // TACT has no case for them; everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_talking_activator_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_talking_activator(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSTalkingActivator(std::move(fields));
}

void register_talking_activator_form()
{
    register_form_constructor(22, sizeof(BGSTalkingActivator), &construct_talking_activator_record);
}
