#include "tes_spell_item.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
constexpr std::size_t kSpitCoreSize = 16;
constexpr std::size_t kSpitExtendedSize = 28;

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

std::int32_t read_s32(const std::uint8_t* data) noexcept
{
    return static_cast<std::int32_t>(read_u32(data));
}

// The engine reaches the float through memcpy, so the bit pattern is copied rather than aliased.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Chunk consumers take a C string: the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(SpellFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("SPEL ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

// SPIT: the 16-byte ActorEffectData block, optionally followed by cast time, range and charge time.
bool read_spell_data(SpellFields& result, const std::uint8_t* data, std::size_t size)
{
    if (!require_size(result, "SPIT", size, kSpitCoreSize))
        return false;

    result.spellType = read_u32(data);
    result.cost = read_s32(data + 4);
    result.level = read_u32(data + 8);
    result.flags = data[12];

    if (size >= kSpitExtendedSize)
    {
        result.castTime = read_f32(data + 16);
        result.range = read_u32(data + 20);
        result.chargeTime = read_f32(data + 24);
    }
    else if (size > kSpitCoreSize)
    {
        // The core block is complete but the optional extension stops part-way; do not read past the chunk.
        result.error = "SPEL SPIT is shorter than 28 bytes";
        return false;
    }
    return true;
}
} // namespace

SpellItem::SpellItem(SpellFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), spellType_(fields.spellType),
      cost_(fields.cost), level_(fields.level), flags_(fields.flags), castTime_(fields.castTime),
      range_(fields.range), chargeTime_(fields.chargeTime), icon_(std::move(fields.icon)),
      messageIcon_(std::move(fields.messageIcon)), hasDescription_(fields.hasDescription),
      effects_(std::move(fields.effects))
{
    set_form_type(kFormType);
}

SpellFields decode_spell(const std::uint8_t* payload, std::size_t size)
{
    SpellFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // EFID appends the next entry; its EFIT fills the most recent one, mirroring EffectItemList's append-then-fill.
    bool hasPendingEffect = false;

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
        else if (tag == "SPIT")
        {
            if (!read_spell_data(result, data, field.payloadSize))
                return result;
        }
        else if (tag == "ICON")
        {
            result.icon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MICO")
        {
            result.messageIcon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DESC")
        {
            // TESDescription stores a plugin-file offset in the reference; this payload carries no text to decode.
            result.hasDescription = true;
        }
        else if (tag == "EFID")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            SpellEffectEntry entry;
            entry.effect = read_u32(data);
            result.effects.push_back(entry);
            hasPendingEffect = true;
        }
        else if (tag == "EFIT")
        {
            // MagicEffectEntry: magnitude, area, duration, range/type and associated actor value, five dwords. A
            // missing EFID leaves the default zero FormID rather than dropping the entry.
            if (!require_size(result, tag, field.payloadSize, 20))
                return result;
            if (!hasPendingEffect)
            {
                result.effects.emplace_back();
                hasPendingEffect = true;
            }
            SpellEffectEntry& entry = result.effects.back();
            entry.magnitude = read_s32(data);
            entry.area = read_s32(data + 4);
            entry.duration = read_s32(data + 8);
            entry.range = read_s32(data + 12);
            entry.actorValue = read_s32(data + 16);
            hasPendingEffect = false;
        }
        // CTDA conditions belong to the effect list and are not stored in this data-only type. Unknown tags are
        // ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_spell_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_spell(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) SpellItem(std::move(fields));
}

void register_spell_form()
{
    register_form_constructor(SpellItem::kFormType, sizeof(SpellItem), &construct_spell_record);
}
