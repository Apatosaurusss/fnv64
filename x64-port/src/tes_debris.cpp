#include "tes_debris.hpp"

#include <algorithm>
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

BGSDebris::BGSDebris(DebrisFields fields)
    : editorId_(std::move(fields.editorId)), models_(std::move(fields.models))
{
    set_form_type(kFormType);
}

DebrisFields decode_debris(const std::uint8_t* payload, std::size_t size)
{
    DebrisFields result;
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
            // The reference alloca's the chunk size and asks GetChunkData for 512 bytes; normal editor IDs are well
            // below that. Read the whole chunk as a C string.
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "OBND")
        {
            // TESForm::readOBNDSubRecord copies the 12-byte bound volume into a zeroed destination, but BGSDebris has
            // no bound-data member, so there is nothing to retain. A short chunk zero-fills its missing bytes.
        }
        else if (tag == "DATA")
        {
            // One entry: u8 chance, a NUL-terminated model path, and an optional u8 flags byte. GetChunkData copies
            // exactly the chunk, so a missing flags byte stays zero and a path without a terminator runs to the end.
            if (field.payloadSize == 0)
                continue;

            DebrisModelEntry entry;
            entry.chance = data[0];

            const std::size_t textOffset = 1;
            const auto* text = reinterpret_cast<const char*>(data + textOffset);
            const std::size_t textSize = static_cast<std::size_t>(field.payloadSize) - textOffset;
            const auto* nul = static_cast<const char*>(std::memchr(text, 0, textSize));
            const std::size_t pathSize =
                nul ? static_cast<std::size_t>(nul - text) : textSize;
            entry.path.assign(text, pathSize);

            // The flags byte follows the terminator. Without a terminator the reference never advances past the path,
            // so flags stays at its zero-filled default.
            if (nul)
            {
                const std::size_t flagsOffset = textOffset + pathSize + 1;
                if (flagsOffset < static_cast<std::size_t>(field.payloadSize))
                    entry.flags = data[flagsOffset];
            }

            // AddDebrisData returns null for a zero chance or an empty path, and InsertDebrisIfValid repeats the check.
            if (entry.chance == 0 || entry.path.empty())
                continue;

            result.models.push_back(std::move(entry));
        }
        else if (tag == "MODL")
        {
            // FileEntryList::Load reads 24-byte model texture entries for the current debris entry. That runtime model
            // data is not retained; a size that is not a multiple of 24 is ignored by the reference as well.
        }
        // Everything else is ignored, as the reference switch has no default case.
    }

    // AddDebrisData inserts with DebrisSortFunction: greater chance first, then ascending path.
    std::stable_sort(result.models.begin(), result.models.end(),
                     [](const DebrisModelEntry& left, const DebrisModelEntry& right) {
                         if (left.chance != right.chance)
                             return left.chance > right.chance;
                         return left.path < right.path;
                     });

    return result;
}

FormBase* construct_debris_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_debris(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSDebris(std::move(fields));
}

void register_debris_form()
{
    register_form_constructor(BGSDebris::kFormType, sizeof(BGSDebris), &construct_debris_record);
}
