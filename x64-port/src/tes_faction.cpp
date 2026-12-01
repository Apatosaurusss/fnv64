#include "tes_faction.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint32_t read_u32(const std::uint8_t* data, std::size_t available) noexcept
{
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4 && index < available; ++index)
        value |= static_cast<std::uint32_t>(data[index]) << (index * 8);
    return value;
}

std::uint32_t read_u32_at(const std::uint8_t* data, std::size_t available, std::size_t offset) noexcept
{
    return offset < available ? read_u32(data + offset, available - offset) : 0;
}

// The XNAM reaction words are ints in the reference; copy the bits so a sign bit is not implementation-defined.
std::int32_t read_i32_at(const std::uint8_t* data, std::size_t available, std::size_t offset) noexcept
{
    const auto bits = read_u32_at(data, available, offset);
    std::int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// FactionLoader::LoadFactionRecord's legacy path copies one byte into `char byteData` and assigns it to the u32
// FactionSaveData::iFlags, so MSVC sign-extends it.
std::uint32_t sign_extend_byte(std::uint8_t byte) noexcept
{
    std::int8_t value = 0;
    std::memcpy(&value, &byte, sizeof(value));
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(value));
}

// The engine hands fixed-size chunks to GetChunkData, which copies only the bytes present; the destination's
// remaining bytes stay zero here. The C-string tags instead reach a string consumer, where a missing terminator means
// "the whole chunk" and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

TESFaction::TESFaction(FactionFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), boundData_(fields.boundData),
      hasBoundData_(fields.hasBoundData), flags_(fields.flags), majorCrimeCount_(fields.majorCrimeCount),
      minorCrimeCount_(fields.minorCrimeCount), reactions_(std::move(fields.reactions)),
      ranks_(std::move(fields.ranks)), reputation_(fields.reputation)
{
    set_form_type(kFormType);
}

void TESFaction::apply_save_state(const FactionSaveState& state)
{
    // Copy any allocating state before touching the form so allocation failure cannot leave it half-restored.
    auto reactions = state.reactions;
    if (state.formFlags)
    {
        constexpr std::uint32_t kFactionSaveFlagMask = 0x40000c20u;
        set_form_flags((form_flags() & ~kFactionSaveFlagMask) | (*state.formFlags & kFactionSaveFlagMask));
    }
    if (reactions)
        reactions_.swap(*reactions);
    if (state.factionFlags)
        flags_ = *state.factionFlags;
    if (state.crimeCounts)
    {
        majorCrimeCount_ = (*state.crimeCounts)[0];
        minorCrimeCount_ = (*state.crimeCounts)[1];
    }
}

FactionFields decode_faction(const std::uint8_t* payload, std::size_t size, std::uint32_t formVersion)
{
    FactionFields result;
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
        const auto available = static_cast<std::size_t>(field.payloadSize);

        if (tag == "EDID")
        {
            // GetChunkData(pEditorId, 0x200): at most 512 bytes are copied even when the chunk is longer.
            const auto capped = available < kFactionEditorIdBytes ? available : kFactionEditorIdBytes;
            result.editorId = read_c_string(data, capped);
        }
        else if (tag == "OBND")
        {
            const auto copied = available < kFactionBoundDataBytes ? available : kFactionBoundDataBytes;
            std::memcpy(result.boundData.data(), data, copied);
            result.hasBoundData = true;
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, available);
        }
        else if (tag == "XNAM")
        {
            // ReactionInfo is read as exactly 0xC bytes; a shorter chunk zero-fills the missing words.
            FactionRelation reaction;
            reaction.target = read_u32(data, available);
            reaction.reaction = read_i32_at(data, available, 4);
            reaction.fightReaction = read_i32_at(data, available, 8);
            result.reactions.push_back(reaction);
        }
        else if (tag == "DATA")
        {
            if (formVersion < 9)
                result.flags = available > 0 ? sign_extend_byte(data[0]) : 0;
            else
                result.flags = read_u32(data, available);
        }
        else if (tag == "RNAM")
        {
            // The reference's RNAM case only allocates and appends a rank; none of the chunk is read. The rank's
            // number is therefore its position in this list, and any payload bytes in the chunk are ignored.
            result.ranks.emplace_back();
        }
        else if (tag == "MNAM")
        {
            if (!result.ranks.empty())
                result.ranks.back().maleName = read_c_string(data, available);
        }
        else if (tag == "FNAM")
        {
            if (!result.ranks.empty())
                result.ranks.back().femaleName = read_c_string(data, available);
        }
        else if (tag == "INAM")
        {
            if (!result.ranks.empty())
                result.ranks.back().insignia = read_c_string(data, available);
        }
        else if (tag == "WMI1")
        {
            // The reference only stores the reputation when the FormID is non-zero; zero is also the reset value.
            result.reputation = read_u32(data, available);
        }
        // CNAM and CTDA are not cases in the retail switch, and every other unknown tag is skipped for the same
        // reason. CTDA in particular is not a rank condition: the reference loads none.
    }
    return result;
}

FormBase* construct_faction_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_faction(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESFaction(std::move(fields));
}

void register_faction_form()
{
    register_form_constructor(TESFaction::kFormType, sizeof(TESFaction), &construct_faction_record);
}
