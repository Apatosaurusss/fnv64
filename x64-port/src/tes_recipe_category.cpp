#include "tes_recipe_category.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

BGSRecipeCategory::BGSRecipeCategory(RecipeCategoryFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), data_(fields.data)
{
    set_form_type(kFormType);
}

RecipeCategoryFields decode_recipe_category(const std::uint8_t* payload, std::size_t size)
{
    RecipeCategoryFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* chunk = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            // Load passes 0x200 to GetChunkData but the editor id itself is NUL-terminated; a missing terminator means
            // the whole chunk, matching the sibling RCPE/LSCR readers.
            result.editorId = read_c_string(chunk, field.payloadSize);
        }
        else if (tag == "OBND")
        {
            // The reference forwards OBND to TESForm::readOBNDSubRecord, which reads 12 bytes; RCCT has no bounds
            // member, so only the wire width matters.
            if (field.payloadSize < 12)
            {
                result.error = "RCCT OBND is shorter than 12 bytes";
                return result;
            }
        }
        else if (tag == "FULL")
        {
            // TESFullNameLoader::LoadFullNameChunk stores the name string.
            result.fullName = read_c_string(chunk, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // ReadTypedData copies min(chunk size, 1) into the ByteFlags field. A short or empty chunk therefore keeps
            // the default zero, and a longer chunk contributes only its first byte.
            if (field.payloadSize > 0)
                result.data = chunk[0];
        }
        // Every other tag is ignored: the reference switch has no case for ICON/MODL/DESC or any other tag.
    }
    return result;
}

FormBase* construct_recipe_category_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_recipe_category(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSRecipeCategory(std::move(fields));
}

void register_recipe_category_form()
{
    register_form_constructor(BGSRecipeCategory::kFormType, sizeof(BGSRecipeCategory),
                              &construct_recipe_category_record);
}
