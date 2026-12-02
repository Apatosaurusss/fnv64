#include "tes_object_ingr.hpp"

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
    const auto bits = read_u16(data);
    return bits <= 0x7fffu ? static_cast<std::int16_t>(bits)
                           : static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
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

// TESForm::LoadData (0x004861f0) reaches the float with memcpy, so the bit pattern is copied rather than aliased.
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
} // namespace

IngredientItem::IngredientItem(IngrFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), script_(fields.script), value_(fields.value), weight_(fields.weight),
      icon_(std::move(fields.icon)), effects_(fields.effects), effectCount_(fields.effectCount)
{
    set_form_type(kFormType);
}

IngrFields decode_ingr(const std::uint8_t* payload, std::size_t size)
{
    IngrFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // EFIT belongs to the most recent EFID. kIngrMaxEffects means "no stored entry" (an orphan EFIT or an effect past
    // the fourth slot).
    std::size_t activeEffect = kIngrMaxEffects;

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
            // TESBoundObject::LoadBoundData (0x0050e810) reads 12 bytes unconditionally.
            if (field.payloadSize < 12)
            {
                result.error = "INGR OBND is shorter than 12 bytes";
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
            // MODT/MODD/MOSD/MODS are the texture list, flags and swap list, not a model path.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ICON")
        {
            result.icon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI")
        {
            if (field.payloadSize < sizeof(FormId))
            {
                result.error = "INGR SCRI is shorter than 4 bytes";
                return result;
            }
            result.script = read_u32(data);
        }
        else if (tag == "DATA")
        {
            // MagicItemObject::Load copies GetDataSize() bytes into the value/weight pair. GetChunkData zero-fills the
            // destination and copies min(chunk, 8), so a short chunk keeps its leading bytes and leaves the rest zero.
            std::uint8_t block[8] = {};
            const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
            std::memcpy(block, data, copied);
            result.value = read_s32(block);
            result.weight = read_f32(block + 4);
        }
        else if (tag == "EFID")
        {
            if (field.payloadSize < sizeof(FormId))
            {
                result.error = "INGR EFID is shorter than 4 bytes";
                return result;
            }
            const FormId id = read_u32(data);
            if (result.effectCount < kIngrMaxEffects)
            {
                activeEffect = result.effectCount;
                result.effects[activeEffect].effect = id;
                ++result.effectCount;
            }
            else
            {
                // The reference list is unbounded; an ingredient only has four slots, so extra entries are dropped.
                activeEffect = kIngrMaxEffects;
            }
        }
        else if (tag == "EFIT")
        {
            // EffectItem::Load zeroes and then reads exactly 20 bytes of MagicEffectEntry.
            if (field.payloadSize < 20)
            {
                result.error = "INGR EFIT is shorter than 20 bytes";
                return result;
            }
            if (activeEffect < kIngrMaxEffects)
            {
                auto& entry = result.effects[activeEffect];
                entry.magnitude = read_s32(data);
                entry.area = read_s32(data + 4);
                entry.duration = read_s32(data + 8);
                entry.range = read_s32(data + 12);
                entry.actorValue = read_s32(data + 16);
            }
        }
        // CTDA belongs to the current EffectItem's conditions; ETYP, DEST/DSTD and the MOD* auxiliaries are owned by
        // components the port does not model yet. Unknown tags are ignored, as the reference has no default case.
    }
    return result;
}

FormBase* construct_ingr_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_ingr(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) IngredientItem(std::move(fields));
}

void register_ingr_form()
{
    register_form_constructor(IngredientItem::kFormType, sizeof(IngredientItem), &construct_ingr_record);
}
