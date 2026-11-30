#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESFaction (FACT, form type 8). The reference class is 0x4c bytes: TESForm (0x18), TESFullName (0x0c),
// TESReactionForm (0x10), the 4-byte FactionSaveData at 0x34, TESReputation* at 0x38, the rank list at 0x3c and the
// two crime counters at 0x44/0x48.
//
// Addresses: TESFaction::TESFaction 0x005fc680, ResetFormData 0x005fc800, ClearRankDataList 0x005fc860,
// FactionLoader::LoadFactionRecord (TESFaction::Load) 0x005fcb70, AddRank 0x005fd460.
//
// The retail switch (0x005fcb70) has these cases, confirmed against the jump table at 0x005fcee8 / 0x005fcefc:
//   EDID 0x44494445  C string; GetChunkData is called with 0x200, so at most 512 bytes reach the editor ID
//   OBND 0x444e424f  readOBNDSubRecord; 12 bytes. TESFaction has no bound member, so the bytes are kept raw here
//   FULL 0x4c4c5546  TESFullNameLoader::LoadFullNameChunk, C string
//   XNAM 0x4d414e58  exactly 12 bytes: target FormID, int32 reaction, int32 fight reaction. Appended in file order
//   DATA 0x41544144  form version < 9 reads one byte and sign-extends it into the u32; otherwise 4 bytes little-endian
//   RNAM 0x4d414e52  opens a rank. The reference only allocates and appends FactionRankPresentation; it never reads
//                    the 4 bytes, so rank order is record order. The value is retained here as rank.number
//   MNAM 0x4d414e4d  male rank name, C string, written to the open rank (+0x00)
//   FNAM 0x4d414e46  female rank name, C string, written to the open rank (+0x08)
//   INAM 0x4d414e49  insignia texture path, C string, written to the open rank (+0x10)
//   WMI1 0x31494d57  4-byte reputation FormID; the reference stores the pointer only when the value is non-zero
//   default          skipped, because the switch has no default case
//
// CNAM (0x4d414e43) is not a case in the retail switch even though 34 vanilla records carry it; it is skipped like
// any other unknown tag, which is also what xEdit's wbFACTAfterLoad does with the unused float. The other tags that
// appear in the wider record definition (DESC, the CNAM float) are likewise not modelled.
//
// Rank conditions. A rank's embedded condition blob is the 28-byte TESConditionItem image carried by CTDA
// (0x41445443). The retail faction switch has no CTDA case, so no vanilla FNV record contains one; the data class
// still retains the bytes raw and in record order, attached to the rank that was open when they appeared, so a rank
// condition is not silently discarded. A CTDA before the first RNAM goes to FactionFields::conditions. CTDA shorter
// than 28 bytes is malformed; a longer chunk is truncated to the 28-byte item, following the perk reader.
//
// Fixed chunks are zero-filled when shorter than their reader: the reference's GetChunkData copies only the bytes the
// chunk holds into zero-initialised storage. That applies to DATA, OBND, XNAM, RNAM and WMI1. The C-string tags are
// not fixed-width; an optional terminator ends them, otherwise the whole chunk is the text.

inline constexpr std::size_t kFactionRelationBytes = 12; // XNAM
inline constexpr std::size_t kFactionBoundDataBytes = 12; // OBND
inline constexpr std::size_t kFactionDataBytes = 4;       // DATA, form version >= 9
inline constexpr std::size_t kFactionLegacyDataBytes = 1; // DATA, form version < 9
inline constexpr std::size_t kFactionConditionBytes = 28; // CTDA / TESConditionItem
inline constexpr std::size_t kFactionEditorIdBytes = 0x200; // EDID GetChunkData cap

// FNV retail records are form version 15, which takes the four-byte DATA path.
inline constexpr std::uint32_t kFactionFormVersion = 15;

// XNAM: ReactionInfo / TESReactionForm entry. The reference reads the two signed values as raw words and byte-swaps
// them on a big-endian file, so the port keeps the signed interpretation of the same little-endian bits.
struct FactionRelation
{
    FormId target = 0;              // +0x00
    std::int32_t reaction = 0;      // +0x04
    std::int32_t fightReaction = 0; // +0x08
};

// One raw 28-byte TESConditionItem (CTDA) image.
using FactionConditionBlob = std::array<std::uint8_t, kFactionConditionBytes>;

// One RNAM rank and the MNAM/FNAM/INAM text that follows it. FactionRankPresentation itself is 28 bytes (two
// BSStringT<char> and a TESTexture), but that in-memory layout is not reproduced; only the decoded values are.
struct FactionRank
{
    std::uint32_t number = 0;      // RNAM; the reference ignores the bytes and uses list order
    std::string maleName;          // MNAM
    std::string femaleName;        // FNAM
    std::string insignia;          // INAM
    std::vector<FactionConditionBlob> conditions; // CTDA, record order
};

// What a FACT record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form.
struct FactionFields
{
    std::string editorId;                            // EDID
    std::string fullName;                            // FULL
    std::array<std::uint8_t, kFactionBoundDataBytes> boundData{}; // OBND, raw zero-filled
    bool hasBoundData = false;
    std::uint32_t flags = 0;                         // DATA (FactionSaveData::iFlags)
    std::vector<FactionRelation> reactions;          // XNAM, record order
    std::vector<FactionRank> ranks;                  // RNAM groups, record order
    std::vector<FactionConditionBlob> conditions;    // CTDA before the first RNAM, record order
    FormId reputation = 0;                           // WMI1
    std::string error;
};

// Decodes the fields above. formVersion selects the DATA width, exactly as FactionLoader::LoadFactionRecord does.
FactionFields decode_faction(const std::uint8_t* payload, std::size_t size,
                             std::uint32_t formVersion = kFactionFormVersion);

class TESFaction final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 8;

    TESFaction() noexcept { set_form_type(kFormType); }
    explicit TESFaction(FactionFields fields);
    ~TESFaction() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::array<std::uint8_t, kFactionBoundDataBytes>& bound_data() const noexcept { return boundData_; }
    bool has_bound_data() const noexcept { return hasBoundData_; }
    std::uint32_t flags() const noexcept { return flags_; }
    const std::vector<FactionRelation>& reactions() const noexcept { return reactions_; }
    const std::vector<FactionRank>& ranks() const noexcept { return ranks_; }
    const std::vector<FactionConditionBlob>& conditions() const noexcept { return conditions_; }
    FormId reputation() const noexcept { return reputation_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::array<std::uint8_t, kFactionBoundDataBytes> boundData_{};
    bool hasBoundData_ = false;
    std::uint32_t flags_ = 0;
    std::vector<FactionRelation> reactions_;
    std::vector<FactionRank> ranks_;
    std::vector<FactionConditionBlob> conditions_;
    FormId reputation_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_faction_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 8 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_faction_form();
