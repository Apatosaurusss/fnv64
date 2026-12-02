#include "tes_combat_style.hpp"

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

// The reference hands the chunk to a C-string consumer; the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// GetChunkData(&Data, N) requires N readable bytes from the chunk. Shorter payloads are malformed; a longer chunk only
// contributes its leading N bytes, which is what the loader copies.
bool read_words(const std::uint8_t* data, std::size_t size, std::uint32_t* out, std::size_t count, const char* tag,
                std::string& error)
{
    const std::size_t expected = count * sizeof(std::uint32_t);
    if (size < expected)
    {
        error = std::string("CSTY ") + tag + " is shorter than " + std::to_string(expected) + " bytes";
        return false;
    }
    for (std::size_t index = 0; index < count; ++index)
        out[index] = read_u32(data + index * sizeof(std::uint32_t));
    return true;
}

void write_f32(std::uint32_t& word, float value) noexcept
{
    std::memcpy(&word, &value, sizeof(value));
}
} // namespace

TESCombatStyle::TESCombatStyle(CombatStyleFields fields)
    : editorId_(std::move(fields.editorId)), stats_(fields.stats), advanced_(fields.advanced), simple_(fields.simple)
{
    set_form_type(kFormType);
}

CombatStyleFields decode_combat_style(const std::uint8_t* payload, std::size_t size, std::uint32_t formVersion)
{
    CombatStyleFields result;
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
            // readOBNDSubRecord reads 12 bytes into the form's bound data; TESCombatStyle has no such member.
            if (field.payloadSize < 12)
            {
                result.error = "CSTY OBND is shorter than 12 bytes";
                return result;
            }
        }
        else if (tag == "CSTD")
        {
            if (!read_words(data, field.payloadSize, result.stats.data.data(), CombatStyleData::kCount, "CSTD",
                            result.error))
                return result;
        }
        else if (tag == "CSAD")
        {
            if (!read_words(data, field.payloadSize, result.advanced.data.data(), AdvancedCombatStyleData::kCount,
                            "CSAD", result.error))
                return result;
        }
        else if (tag == "CSSD")
        {
            if (!read_words(data, field.payloadSize, result.simple.data.data(), SimpleCombatStyleData::kCount,
                            "CSSD", result.error))
                return result;
        }
        // Everything else is ignored, as the reference switch has no default case.
    }

    // Load's post-loop fixup: for form version below 12 it writes 1.0f over the two flagged CSSD words.
    if (formVersion < 12)
    {
        write_f32(result.simple.data[8], 1.0f);
        write_f32(result.simple.data[11], 1.0f);
    }
    return result;
}

FormBase* construct_combat_style_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_combat_style(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESCombatStyle(std::move(fields));
}

void register_combat_style_form()
{
    register_form_constructor(TESCombatStyle::kFormType, sizeof(TESCombatStyle), &construct_combat_style_record);
}
