#include "tes_object_flor.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_object_ingr.hpp"
#include "tes_script_form.hpp"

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

// Load reads these through GetChunkData(&value); a chunk that cannot supply the value is malformed.
bool require_size(FlorFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("FLOR ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

TESObjectFLOR::TESObjectFLOR(FlorFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      model_(std::move(fields.model)), script_(fields.script), ingredient_(fields.ingredient),
      produceChance_(fields.produceChance)
{
    set_form_type(kFormType);
}

FlorReferenceResolution TESObjectFLOR::resolve_script_and_ingredient(const FormRegistry& registry)
{
    FlorReferenceResolution result;
    if (script_ != 0 && registry.find_as<Script>(script_) == nullptr)
    {
        script_ = 0;
        result.missingScript = true;
    }
    if (ingredient_ != 0 && registry.find_as<IngredientItem>(ingredient_) == nullptr)
    {
        ingredient_ = 0;
        result.missingIngredient = true;
    }
    return result;
}

FlorFields decode_flor(const std::uint8_t* payload, std::size_t size)
{
    FlorFields result;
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
            if (!require_size(result, "OBND", field.payloadSize, 12))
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
            // MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the count-prefixed
            // texture-swap list (TESModel::LoadModelData). Reading any of those as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI")
        {
            // ReadChunkInt(&uiScript); the chunk must supply the whole 32-bit FormID.
            if (!require_size(result, "SCRI", field.payloadSize, sizeof(FormId)))
                return result;
            result.script = read_u32(data);
        }
        else if (tag == "PFIG")
        {
            // TESProduceForm::SetIngredient is a chunk int; pFormIngredient lives at produce form +0x4.
            if (!require_size(result, "PFIG", field.payloadSize, sizeof(FormId)))
                return result;
            result.ingredient = read_u32(data);
        }
        else if (tag == "PFPC")
        {
            // SetAllProductionChances copies exactly four bytes into TESProduceForm::iProduceChance[4] (+0x8).
            if (!require_size(result, "PFPC", field.payloadSize, 4))
                return result;
            for (std::size_t i = 0; i < result.produceChance.size(); ++i)
                result.produceChance[i] = data[i];
        }
        // DEST/DSTD are skipped until BGSDestructibleObjectForm is ported; model auxiliaries and everything else are
        // ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_flor_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_flor(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectFLOR(std::move(fields));
}

void register_flor_form()
{
    register_form_constructor(TESObjectFLOR::kFormType, sizeof(TESObjectFLOR), &construct_flor_record);
}
