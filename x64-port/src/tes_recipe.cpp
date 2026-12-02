#include "tes_recipe.hpp"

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

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// The reference reads these as one word with GetChunkData; a chunk that cannot supply the word is malformed.
bool read_u32_chunk(const std::uint8_t* data, std::size_t size, std::uint32_t& out,
                    std::string_view tag, std::string& error)
{
    if (size < 4)
    {
        error = "RCPE " + std::string(tag) + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

BGSRecipe::BGSRecipe(RecipeFields fields)
    : editorId_(std::move(fields.editorId)), requiredSkill_(fields.requiredSkill),
      requiredSkillLevel_(fields.requiredSkillLevel), category_(fields.category),
      subCategory_(fields.subCategory), ingredients_(std::move(fields.ingredients)),
      outputs_(std::move(fields.outputs)), conditions_(std::move(fields.conditions))
{
    set_form_type(kFormType);
}

RecipeFields decode_recipe(const std::uint8_t* payload, std::size_t size)
{
    RecipeFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // RCIL/RCOD starts a record that the next RCQY completes. A second item tag before the quantity replaces the
    // pending record, as the reference overwrites its local component pointer.
    struct PendingItem
    {
        RecipeItem item;
        bool output = false;
        bool active = false;
    };
    PendingItem pending;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // RecipeCraftingInfo: skill, skill level, category FormID, subcategory FormID.
            if (field.payloadSize < 16)
            {
                result.error = "RCPE DATA is shorter than 16 bytes";
                return result;
            }
            result.requiredSkill = static_cast<std::int32_t>(read_u32(data));
            result.requiredSkillLevel = static_cast<std::int32_t>(read_u32(data + 4));
            result.category = read_u32(data + 8);
            result.subCategory = read_u32(data + 12);
        }
        else if (tag == "RCIL" || tag == "RCOD")
        {
            // The reference allocates a new QuantityData and remembers the item FormID; RCQY supplies the count.
            std::uint32_t value = 0;
            if (!read_u32_chunk(data, field.payloadSize, value, tag, result.error))
                return result;
            pending.item = RecipeItem{};
            pending.item.formId = value;
            pending.output = tag == "RCOD";
            pending.active = true;
        }
        else if (tag == "RCQY")
        {
            std::uint32_t value = 0;
            if (!read_u32_chunk(data, field.payloadSize, value, "RCQY", result.error))
                return result;
            // A quantity without a preceding item is ignored; zero-quantity records are not added, matching the
            // reference's item != 0 && quantity > 0 finalisation test.
            if (pending.active)
            {
                if (value > 0 && pending.item.formId != 0)
                {
                    pending.item.quantity = value;
                    (pending.output ? result.outputs : result.ingredients).push_back(pending.item);
                }
                pending.active = false;
            }
        }
        else if (tag == "CTDA")
        {
            // TESConditionItem is 0x1c bytes. The raw image is kept in record order; a longer chunk is truncated,
            // as the reference reader copies exactly 28 bytes.
            if (field.payloadSize < sizeof(RecipeCondition))
            {
                result.error = "RCPE CTDA is shorter than 28 bytes";
                return result;
            }
            RecipeCondition blob{};
            std::memcpy(blob.data(), data, blob.size());
            result.conditions.push_back(blob);
        }
        // Every other tag is ignored: OBND and FULL belong to the form base, and the reference switch has no case
        // for COBJ's CNAM/NAM1/BNAM/RNAM or any other tag.
    }
    return result;
}

FormBase* construct_recipe_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_recipe(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSRecipe(std::move(fields));
}

void register_recipe_form()
{
    register_form_constructor(106, sizeof(BGSRecipe), &construct_recipe_record);
}
