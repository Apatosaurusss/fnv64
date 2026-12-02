#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// BGSPerk (PERK, form type 86). The reference class is 0x50 bytes: TESForm (0x18), TESFullName (0x0c),
// TESDescription (0x08) and TESIcon (0x0c) up to 0x38, the 5-byte PerkData at 0x38, a PerkEntryConditionSet at
// 0x40 and the BSSimpleList<BGSPerkEntry*> at 0x48.
//
// Addresses: BGSPerk::BGSPerk 0x005eaab0, LoadForm 0x005eada0, InitItem 0x005ead20, ApplyPerkEntries 0x005eb980,
// AppendPerkEntry 0x005eb410, CheckPlayerConditions 0x005eb5e0, BuildDescriptionString/GetDescription 0x005ebac0.
// BGSPerkEntry::BGSPerkEntry is 0x005e9530 and CreatePerkEntry (BGSPerkEntry::CreatePerkEntryOfType) 0x005e96e0.
//
// The record carries EDID, OBND (ignored, as in the other data classes), FULL, DESC, ICON, the perk DATA block, the
// top-level condition chunks (CTDA) and a sequence of PRKE/PRKF-framed entries. Unknown top-level tags are ignored
// because the LoadForm switch has no default case.
//
// DATA is the serialized PerkData: exactly 5 bytes, while the in-memory x86 struct is 8 because of three trailing
// padding bytes. The bytes are:
//   +0x00 m_bTrait     bool   the perk is a trait
//   +0x01 cLevel       u8     required character level
//   +0x02 m_ucRankCount u8    number of ranks
//   +0x03 bPlayable    bool   selectable in the level-up menu
//   +0x04 bHidden      bool   hidden perk
// LoadForm accepts the legacy 3-byte (trait/level/ranks) and 4-byte (+playable) forms and leaves the missing
// playable/hidden bytes at the constructor defaults. Any other size is rejected; there is no zero-fill.
//
// Perk entry framing, in record order:
//   PRKE  3 bytes: type (u8), rank (u8), priority (u8). It opens an entry.
//   DATA  type-dependent, exactly:
//           type 0 BGSQuestPerkEntry   8 bytes: quest FormID (u32), stage (u8), 3 padding bytes
//           type 1 BGSAbilityPerkEntry 4 bytes: ability/SPEL FormID (u32)
//           type 2 BGSEntryPointPerkEntry 3 bytes: entry point (u8), function (u8), condition count (u8)
//         The type byte from PRKE therefore selects the DATA payload size and meaning. Types above 2 are rejected:
//         CreatePerkEntry returns null for them and LoadForm fails the record.
//   PRKC  1 byte: condition-set index for the following CTDA chunks (kept raw, see below).
//   CTDA  28-byte TESConditionItem blob (0x1c bytes); repeated.
//   EPFT  1 byte: function-data type. EPFD/EPF2 (and the SCHR/SCDA/SCTX/SCRO/SCRV script payloads) follow it.
//   PRKF  0 bytes: closes the entry. A missing PRKF at end of payload is an error.
//
// The entry function payload is not decoded: PRKC and every EPFT/EPFD/EPF2/EPDT/SCHR/SCDA/SCTX/SCRO/SCRV chunk are
// retained as raw tag+bytes in PerkEntry::chunks, in record order, so no type-dependent data is lost. The conditions
// are likewise not decoded: CTDA is stored as a raw 28-byte blob. Top-level CTDA blobs go to PerkFields::conditions;
// CTDA inside PRKE/PRKF goes to PerkEntry::conditions. Both keep record order, and the PRKC selector is not applied to
// the list (it remains available in the raw chunk list). This is the documented scope limit for conditions.

// One raw 28-byte TESConditionItem (CTDA) image.
using ConditionBlob = std::array<std::uint8_t, 28>;

// One raw chunk retained from inside a perk entry. `type` holds the four on-disk tag bytes.
struct PerkEntryChunk
{
    std::array<char, 4> type{};
    std::vector<std::uint8_t> payload;
};

// The decoded 5-byte PerkData. Defaults are the constructor/ResetFormData zeros.
struct PerkData
{
    bool trait = false;        // +0x00 m_bTrait
    std::uint8_t level = 0;    // +0x01 cLevel
    std::uint8_t rankCount = 0; // +0x02 m_ucRankCount
    bool playable = false;     // +0x03 bPlayable
    bool hidden = false;       // +0x04 bHidden
};

// One PRKE/PRKF entry. The DATA fields that are meaningful depend on `type`.
struct PerkEntry
{
    std::uint8_t type = 0;      // PRKE +0: 0 quest, 1 ability, 2 entry point
    std::uint8_t rank = 0;      // PRKE +1
    std::uint8_t priority = 0;  // PRKE +2
    // DATA, interpreted according to `type`.
    FormId form = 0;            // type 0 quest, type 1 ability (SPEL)
    std::uint8_t stage = 0;     // type 0
    std::uint8_t entryPoint = 0;    // type 2
    std::uint8_t function = 0;      // type 2
    std::uint8_t conditionCount = 0; // type 2
    std::vector<ConditionBlob> conditions; // CTDA inside the entry, record order
    std::vector<PerkEntryChunk> chunks;    // PRKC and function-data chunks, record order
};

// What a PERK record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form.
struct PerkFields
{
    std::string editorId;              // EDID
    std::string fullName;              // FULL
    std::string description;           // DESC
    std::string icon;                  // ICON
    PerkData data;                     // DATA, 5 bytes (legacy 3/4 accepted)
    std::vector<ConditionBlob> conditions; // top-level CTDA, record order
    std::vector<PerkEntry> entries;   // PRKE...PRKF, record order
    std::string error;
};

// Decodes the fields above. Short fixed-size chunks are errors: DATA outside 3/4/5 bytes, PRKE below 3, a
// type-specific entry DATA that does not match its type, PRKC/EPFT not exactly 1 byte, CTDA below 28 bytes, and a
// PRKE left open at end of payload. PRKF payloads are ignored, as the reference terminator reads no bytes.
PerkFields decode_perk(const std::uint8_t* payload, std::size_t size);

class BGSPerk : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 86;
    static constexpr std::size_t kDataSize = 5;

    BGSPerk() noexcept { set_form_type(kFormType); }
    explicit BGSPerk(PerkFields fields);
    ~BGSPerk() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& description() const noexcept { return description_; }
    const std::string& icon() const noexcept { return icon_; }
    const PerkData& data() const noexcept { return data_; }

    bool is_trait() const noexcept { return data_.trait; }
    std::uint8_t level() const noexcept { return data_.level; }
    std::uint8_t rank_count() const noexcept { return data_.rankCount; }
    bool is_playable() const noexcept { return data_.playable; }
    bool is_hidden() const noexcept { return data_.hidden; }

    const std::vector<ConditionBlob>& conditions() const noexcept { return conditions_; }
    const std::vector<PerkEntry>& entries() const noexcept { return entries_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::string description_;
    std::string icon_;
    PerkData data_;
    std::vector<ConditionBlob> conditions_;
    std::vector<PerkEntry> entries_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_perk_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 86 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_perk_form();
