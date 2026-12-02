#include "tes_object_alch.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_sound.hpp"
#include "tes_script_form.hpp"
#include "tes_spell_item.hpp"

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

std::int32_t read_s32(const std::uint8_t* data) noexcept
{
    return static_cast<std::int32_t>(read_u32(data));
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

bool require_size(AlchFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("ALCH ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

// AlchemyItemData (ENIT) is 20 serialized bytes. ResetFormData (0x00402ea0) sets the same fields to -1/0/0/0/0.
void read_alchemy_state(AlchFields& result, const std::uint8_t* data)
{
    result.value = read_s32(data);
    result.flags = data[4];
    result.withdrawalEffect = read_u32(data + 8);
    result.addictionChance = read_f32(data + 12);
    result.consumeSound = read_u32(data + 16);
}
} // namespace

AlchemyItem::AlchemyItem(AlchFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), icon_(std::move(fields.icon)), script_(fields.script),
      pickupSound_(fields.pickupSound), putdownSound_(fields.putdownSound), equipmentType_(fields.equipmentType),
      weight_(fields.weight), value_(fields.value), flags_(fields.flags),
      withdrawalEffect_(fields.withdrawalEffect), addictionChance_(fields.addictionChance),
      consumeSound_(fields.consumeSound), effects_(std::move(fields.effects))
{
    set_form_type(kFormType);
}

AlchReferenceResolution AlchemyItem::resolve_direct_references(const FormRegistry& registry)
{
    AlchReferenceResolution result;
    if (script_ != 0 && registry.find_as<Script>(script_) == nullptr)
    {
        script_ = 0;
        result.missingScript = true;
    }
    if (pickupSound_ != 0 && registry.find_as<TESSound>(pickupSound_) == nullptr)
    {
        pickupSound_ = 0;
        result.missingPickupSound = true;
    }
    if (putdownSound_ != 0 && registry.find_as<TESSound>(putdownSound_) == nullptr)
    {
        putdownSound_ = 0;
        result.missingPutdownSound = true;
    }
    if (withdrawalEffect_ != 0 && registry.find_as<SpellItem>(withdrawalEffect_) == nullptr)
    {
        withdrawalEffect_ = 0;
        result.missingWithdrawalEffect = true;
    }
    if (consumeSound_ != 0 && registry.find_as<TESSound>(consumeSound_) == nullptr)
    {
        consumeSound_ = 0;
        result.missingConsumeSound = true;
    }
    return result;
}

AlchFields decode_alch(const std::uint8_t* payload, std::size_t size)
{
    AlchFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // The last EFID still waiting for its EFIT, mirroring the reference's EffectItemList append-then-fill order.
    bool hasPendingEffect = false;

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
            if (!require_size(result, tag, field.payloadSize, 12))
                return result;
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
            // MODT/MODD/MOSD/MODS are texture data, model flags and the swap list, not paths as in ACTI/BOOK.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ICON")
        {
            result.icon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI" || tag == "YNAM" || tag == "ZNAM")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            const auto id = read_u32(data);
            if (tag == "SCRI")
                result.script = id;
            else if (tag == "YNAM")
                result.pickupSound = id;
            else
                result.putdownSound = id;
        }
        else if (tag == "ETYP")
        {
            // BGSEquipType::Load reads one signed dword; -1 is "none".
            if (!require_size(result, tag, field.payloadSize, sizeof(std::int32_t)))
                return result;
            result.equipmentType = read_s32(data);
        }
        else if (tag == "DATA")
        {
            // FNV serializes TESWeightForm as the four-byte float DATA chunk. Some reference-derived notes describe
            // the 20-byte in-memory AlchemyItemData/EITM state instead, so accept that layout too (and the MISC-style
            // value+weight pair) without ever reading past the chunk.
            if (!require_size(result, tag, field.payloadSize, sizeof(float)))
                return result;
            if (field.payloadSize >= 20)
                read_alchemy_state(result, data);
            else if (field.payloadSize >= 8)
            {
                result.value = read_s32(data);
                result.weight = read_f32(data + 4);
            }
            else
            {
                result.weight = read_f32(data);
            }
        }
        else if (tag == "ENIT")
        {
            // Effect data: signed value, one flags byte plus three unused bytes, withdrawal SPEL FormID, addiction
            // chance and consume sound. The x86 reader copies all 20 bytes into AlchemyItemData at +0xb8.
            if (!require_size(result, tag, field.payloadSize, 20))
                return result;
            read_alchemy_state(result, data);
        }
        else if (tag == "EFID")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            AlchEffectEntry entry;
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
            AlchEffectEntry& entry = result.effects.back();
            entry.magnitude = read_s32(data);
            entry.area = read_u32(data + 4);
            entry.duration = read_u32(data + 8);
            entry.range = read_u32(data + 12);
            entry.actorValue = read_s32(data + 16);
            hasPendingEffect = false;
        }
        // CTDA conditions belong to the effect list, and DEST/DSTD to the destruction component; neither is stored in
        // this data-only type. Unknown tags are ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_alch_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_alch(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) AlchemyItem(std::move(fields));
}

void register_alch_form()
{
    register_form_constructor(AlchemyItem::kFormType, sizeof(AlchemyItem), &construct_alch_record);
}
