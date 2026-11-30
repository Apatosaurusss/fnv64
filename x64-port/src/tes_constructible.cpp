#include "tes_constructible.hpp"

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

// The reference reads these as one word with GetChunkData(&value); a chunk that cannot supply the word is malformed.
bool read_u32_chunk(const std::uint8_t* data, std::size_t size, std::uint32_t& out, const char* tag,
                    std::string& error)
{
    if (size < 4)
    {
        error = std::string("COBJ ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

BGSConstructibleObject::BGSConstructibleObject(ConstructibleFields fields)
    : editorId_(std::move(fields.editorId)), createdItem_(fields.createdItem),
      createdCount_(fields.createdCount), workbench_(fields.workbench),
      requiredItemList_(fields.requiredItemList), conditions_(std::move(fields.conditions)),
      components_(std::move(fields.components))
{
    set_form_type(kFormType);
}

ConstructibleFields decode_constructible(const std::uint8_t* payload, std::size_t size)
{
    ConstructibleFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // FVPA starts a component that the next FVPL completes. CNTO carries its own count and clears the state.
    bool pendingFvpa = false;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "CNAM")
        {
            // Reference pCreatedItem (+0xb0): the created item is a TESBoundObject FormID.
            std::uint32_t value = 0;
            if (!read_u32_chunk(data, field.payloadSize, value, "CNAM", result.error))
                return result;
            result.createdItem = value;
        }
        else if (tag == "NAM1")
        {
            // Created item count. The reference BGSConstructibleObject has no such member; the FNV/FO4 recipe format
            // uses the word for the output count, and a missing chunk means the usual one output.
            std::uint32_t value = 0;
            if (!read_u32_chunk(data, field.payloadSize, value, "NAM1", result.error))
                return result;
            result.createdCount = static_cast<std::int32_t>(value);
        }
        else if (tag == "BNAM")
        {
            // Required workbench / recipe category keyword (KYWD). The reference object has no workbench slot; this is
            // the recipe-format tag, kept here so the decoded record carries the category.
            std::uint32_t value = 0;
            if (!read_u32_chunk(data, field.payloadSize, value, "BNAM", result.error))
                return result;
            result.workbench = value;
        }
        else if (tag == "RNAM")
        {
            // Reference pRequiredItems (+0xac): a BGSListForm FormID. This is the tag the engine really loads.
            std::uint32_t value = 0;
            if (!read_u32_chunk(data, field.payloadSize, value, "RNAM", result.error))
                return result;
            result.requiredItemList = value;
        }
        else if (tag == "CTDA")
        {
            // TESConditionItem is 0x1c bytes. Decoding the condition is out of scope, so the raw image is kept in
            // record order; a longer chunk is truncated, as the reference reader copies exactly 28 bytes.
            if (field.payloadSize < sizeof(ConditionBlob))
            {
                result.error = "COBJ CTDA is shorter than 28 bytes";
                return result;
            }
            ConditionBlob blob{};
            std::memcpy(blob.data(), data, blob.size());
            result.conditions.push_back(blob);
        }
        else if (tag == "CNTO")
        {
            // CNTO is 8 bytes: a FormID and an int32 count. Counts are signed, like the TESObjectCONT inventory pairs.
            if (field.payloadSize < 8)
            {
                result.error = "COBJ CNTO is shorter than 8 bytes";
                return result;
            }
            ConstructibleComponent component;
            component.formId = read_u32(data);
            component.count = static_cast<std::int32_t>(read_u32(data + 4));
            result.components.push_back(component);
            pendingFvpa = false;
        }
        else if (tag == "FVPA")
        {
            // Fallout 4's component encoding: FVPA is the component FormID, FVPL the count.
            std::uint32_t value = 0;
            if (!read_u32_chunk(data, field.payloadSize, value, "FVPA", result.error))
                return result;
            ConstructibleComponent component;
            component.formId = value;
            result.components.push_back(component);
            pendingFvpa = true;
        }
        else if (tag == "FVPL")
        {
            std::uint32_t value = 0;
            if (!read_u32_chunk(data, field.payloadSize, value, "FVPL", result.error))
                return result;
            // A count without a component is ignored, mirroring a dangling COED in the container loader.
            if (pendingFvpa)
            {
                result.components.back().count = static_cast<std::int32_t>(value);
                pendingFvpa = false;
            }
        }
        // Every other tag is ignored: OBND/FULL/MODL/ICON/MICO/SCRI/DEST/DSTD/DATA belong to the item base, and the
        // reference switch has no default case for anything else.
    }
    return result;
}

FormBase* construct_constructible_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_constructible(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSConstructibleObject(std::move(fields));
}

void register_constructible_form()
{
    register_form_constructor(50, sizeof(BGSConstructibleObject), &construct_constructible_record);
}
