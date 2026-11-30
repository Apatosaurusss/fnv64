#include "tes_perk.hpp"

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

// Chunk text consumers take a C string: the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(PerkFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("PERK ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

void set_size_error(PerkFields& result, std::string_view what, std::size_t actual, std::size_t expected)
{
    result.error =
        std::string("PERK ") + std::string(what) + " is " + std::to_string(actual) + " bytes, expected " +
        std::to_string(expected);
}

// PerkData: 5 serialized bytes. LoadForm also accepts the legacy 3-byte (trait/level/ranks) and 4-byte
// (trait/level/ranks/playable) forms, leaving the absent bytes at their constructor defaults; every other size
// makes LoadForm fail.
bool read_perk_data(PerkFields& result, const std::uint8_t* data, std::size_t size)
{
    if (size != 3 && size != 4 && size != BGSPerk::kDataSize)
    {
        result.error = "PERK DATA is " + std::to_string(size) + " bytes; expected 5 or the legacy 3/4-byte form";
        return false;
    }

    result.data.trait = data[0] != 0;
    result.data.level = data[1];
    result.data.rankCount = data[2];
    if (size >= 4)
        result.data.playable = data[3] != 0;
    if (size >= BGSPerk::kDataSize)
        result.data.hidden = data[4] != 0;
    return true;
}

// The entry DATA payload is selected by the PRKE type byte. The reference's CreatePerkEntry returns null for any
// other type, so LoadForm fails the record rather than falling back to a default.
bool read_entry_data(PerkFields& result, PerkEntry& entry, const std::uint8_t* data, std::size_t size)
{
    switch (entry.type)
    {
    case 0: // BGSQuestPerkEntry: quest FormID, stage, three padding bytes.
        if (size != 8)
        {
            set_size_error(result, "quest entry DATA", size, 8);
            return false;
        }
        entry.form = read_u32(data);
        entry.stage = data[4];
        return true;
    case 1: // BGSAbilityPerkEntry: the SPEL FormID.
        if (size != 4)
        {
            set_size_error(result, "ability entry DATA", size, 4);
            return false;
        }
        entry.form = read_u32(data);
        return true;
    case 2: // BGSEntryPointPerkEntry: entry point, function and condition count.
        if (size != 3)
        {
            set_size_error(result, "entry point DATA", size, 3);
            return false;
        }
        entry.entryPoint = data[0];
        entry.function = data[1];
        entry.conditionCount = data[2];
        return true;
    default:
        result.error = "PERK PRKE has unsupported entry type " + std::to_string(entry.type);
        return false;
    }
}

// Chunks inside PRKE/PRKF that are not DATA/CTDA. PRKC selects the condition set; EPFT selects the function-data
// class, and the remaining tags carry that class's payload. They are retained raw because the payload layout is
// selected by EPFT and is outside this data class's scope.
bool is_entry_chunk(std::string_view tag) noexcept
{
    return tag == "PRKC" || tag == "EPFT" || tag == "EPFD" || tag == "EPF2" || tag == "EPDT" || tag == "SCHR" ||
           tag == "SCDA" || tag == "SCTX" || tag == "SCRO" || tag == "SCRV";
}
} // namespace

BGSPerk::BGSPerk(PerkFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)),
      description_(std::move(fields.description)), icon_(std::move(fields.icon)), data_(fields.data),
      conditions_(std::move(fields.conditions)), entries_(std::move(fields.entries))
{
    set_form_type(kFormType);
}

PerkFields decode_perk(const std::uint8_t* payload, std::size_t size)
{
    PerkFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    bool entryOpen = false;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "PRKE")
        {
            // PRKE opens an entry; PRKF closes it. A nested PRKE means the previous entry is malformed.
            if (entryOpen)
            {
                result.error = "PERK PRKE appears before the previous entry's PRKF";
                return result;
            }
            if (field.payloadSize != 3)
            {
                set_size_error(result, "PRKE", field.payloadSize, 3);
                return result;
            }
            if (data[0] > 2)
            {
                result.error = "PERK PRKE has unsupported entry type " + std::to_string(data[0]);
                return result;
            }

            PerkEntry entry;
            entry.type = data[0];
            entry.rank = data[1];
            entry.priority = data[2];
            result.entries.push_back(std::move(entry));
            entryOpen = true;
        }
        else if (tag == "PRKF")
        {
            // The reference terminator reads no bytes. An unmatched PRKF is ignored: the outer LoadForm switch has
            // no case for it, exactly as an unknown top-level tag.
            if (entryOpen)
                entryOpen = false;
        }
        else if (tag == "DATA")
        {
            if (entryOpen)
            {
                if (!read_entry_data(result, result.entries.back(), data, field.payloadSize))
                    return result;
            }
            else if (!read_perk_data(result, data, field.payloadSize))
            {
                return result;
            }
        }
        else if (tag == "CTDA")
        {
            // TESConditionItem::Load copies 0x1c bytes. Decoding the condition is out of scope, so the raw image is
            // kept; a longer chunk is truncated to the 28-byte item.
            if (!require_size(result, tag, field.payloadSize, sizeof(ConditionBlob)))
                return result;
            ConditionBlob blob{};
            std::memcpy(blob.data(), data, blob.size());
            if (entryOpen)
                result.entries.back().conditions.push_back(blob);
            else
                result.conditions.push_back(blob);
        }
        else if (entryOpen && is_entry_chunk(tag))
        {
            if (tag == "PRKC" || tag == "EPFT")
            {
                if (field.payloadSize != 1)
                {
                    set_size_error(result, tag, field.payloadSize, 1);
                    return result;
                }
            }
            PerkEntryChunk chunk;
            chunk.type = field.type;
            chunk.payload.assign(data, data + field.payloadSize);
            result.entries.back().chunks.push_back(std::move(chunk));
        }
        else if (!entryOpen && tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (!entryOpen && tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (!entryOpen && tag == "DESC")
        {
            // TESDescription keeps a plugin-file cursor in the reference; the chunk payload itself is the text.
            result.description = read_c_string(data, field.payloadSize);
        }
        else if (!entryOpen && tag == "ICON")
        {
            result.icon = read_c_string(data, field.payloadSize);
        }
        // OBND and unknown tags are ignored, matching the reference switch's lack of a default case.
    }

    if (entryOpen)
        result.error = "PERK PRKE is not closed by PRKF";

    return result;
}

FormBase* construct_perk_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_perk(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSPerk(std::move(fields));
}

void register_perk_form()
{
    register_form_constructor(BGSPerk::kFormType, sizeof(BGSPerk), &construct_perk_record);
}
