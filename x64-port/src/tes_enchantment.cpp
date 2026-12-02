#include "tes_enchantment.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
constexpr std::size_t kEnitSize = 16;
constexpr std::size_t kEfitSize = 20;

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

std::int32_t read_s32(const std::uint8_t* data) noexcept
{
    return static_cast<std::int32_t>(read_u32(data));
}

// Chunk consumers take a C string: the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(EnchFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("ENCH ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

// ENIT: the 16-byte effect-data block copied into EnchantmentItem at +0x34. The three bytes after flags are unused and
// retail plugins leave arbitrary values there, so they are skipped rather than decoded.
void read_effect_data(EnchFields& result, const std::uint8_t* data)
{
    result.enchantmentType = read_u32(data);
    result.chargeAmount = read_u32(data + 4);
    result.cost = read_u32(data + 8);
    result.flags = data[12];
}
} // namespace

EnchantmentItem::EnchantmentItem(EnchFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)),
      enchantmentType_(fields.enchantmentType), chargeAmount_(fields.chargeAmount), cost_(fields.cost),
      flags_(fields.flags), effects_(std::move(fields.effects))
{
    set_form_type(kFormType);
}

EnchFields decode_enchantment(const std::uint8_t* payload, std::size_t size)
{
    EnchFields result;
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
        else if (tag == "ENIT")
        {
            // Effect data: type, charge amount, cost, one flags byte and three unused bytes. The reference keeps this
            // block as the 0x10 bytes at +0x34; a shorter chunk is malformed, not a default.
            if (!require_size(result, tag, field.payloadSize, kEnitSize))
                return result;
            read_effect_data(result, data);
        }
        else if (tag == "EFID")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            EnchEffectEntry entry;
            entry.effect = read_u32(data);
            result.effects.push_back(entry);
            hasPendingEffect = true;
        }
        else if (tag == "EFIT")
        {
            // MagicEffectEntry: magnitude, area, duration, range/type and associated actor value, five dwords. A
            // missing EFID leaves the default zero FormID rather than dropping the entry.
            if (!require_size(result, tag, field.payloadSize, kEfitSize))
                return result;
            if (!hasPendingEffect)
            {
                result.effects.emplace_back();
                hasPendingEffect = true;
            }
            EnchEffectEntry& entry = result.effects.back();
            entry.magnitude = read_s32(data);
            entry.area = read_u32(data + 4);
            entry.duration = read_u32(data + 8);
            entry.range = read_u32(data + 12);
            entry.actorValue = read_s32(data + 16);
            hasPendingEffect = false;
        }
        // CTDA conditions belong to the effect list and are not stored in this data-only type. Unknown tags are
        // ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_enchantment_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_enchantment(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) EnchantmentItem(std::move(fields));
}

void register_enchantment_form()
{
    register_form_constructor(EnchantmentItem::kFormType, sizeof(EnchantmentItem), &construct_enchantment_record);
}
