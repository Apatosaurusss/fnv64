#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI

// BGSEncounterZone (ECZN, form type 97 = 0x61).
//
// Reference shape: TESForm, then EncounterZoneData at 0x18 and CellDetachData at 0x20; the reference asserts 0x30.
// BGSEncounterZone::BGSEncounterZone is 0x00525c40, ResetFormData 0x00525d00, Load 0x00525d40, InitItem 0x00525f00,
// Save 0x00525e70. CreateNoZone (0x00526340) seeds the "NoZoneZone" default zone at ref ID 0x1e.
//
// Load reads exactly three chunks: EDID, OBND (TESForm::readOBNDSubRecord) and the 8-byte DATA block. CellDetachData
// is runtime state (detach/attach times and the recalculated zone level), not part of a plugin record, so it is
// dropped; owner resolution (InitItem) and GetCalculatedLevel (0x00526190) belong to later runtime work.

// The serialized DATA block, confirmed against all 17 ECZN records in FalloutNV.esm:
// +0 owner FormID, +4 rank (int8), +5 minimum level (int8), +6 maximum level (int8), +7 flags (uint8).
// Flags: bit 0 = never resets (QNeverReset, 0x00526320), bit 1 = match PC below minimum (QMatchPCBelowMin,
// 0x00526250). The reference's EncounterZoneData header names only one of the two level bytes; the retail records and
// GetChunkData(&Data, 8)/Save's AppendChunk(&Data, 8) show both.
struct EcznFields
{
    std::string editorId;                 // EDID
    BoundVolume bounds;                   // OBND
    FormId owner = 0;                     // DATA +0 (m_pOwnerForm)
    std::int8_t rank = 0;                 // DATA +4 (m_cRank)
    std::int8_t minimumLevel = 0;         // DATA +5 (GetByteAt1D)
    std::int8_t maximumLevel = 0;         // DATA +6
    std::uint8_t flags = 0;               // DATA +7 (cFlags)
    std::string error;
};

// Load's switch: EDID, OBND and DATA. Unknown tags are ignored, as the reference has no default case. OBND shorter
// than 12 bytes and DATA shorter than 8 bytes are malformed fixed-size chunks, not defaults.
EcznFields decode_eczn(const std::uint8_t* payload, std::size_t size);

class BGSEncounterZone final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 97;
    BGSEncounterZone() noexcept { set_form_type(kFormType); }
    explicit BGSEncounterZone(EcznFields fields);
    ~BGSEncounterZone() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    FormId owner() const noexcept { return owner_; }
    std::int8_t rank() const noexcept { return rank_; }
    std::int8_t minimum_level() const noexcept { return minimumLevel_; }
    std::int8_t maximum_level() const noexcept { return maximumLevel_; }
    std::uint8_t flags() const noexcept { return flags_; }

    bool never_resets() const noexcept { return (flags_ & 1u) != 0; }
    bool match_pc_below_minimum() const noexcept { return (flags_ & 2u) != 0; }

private:
    std::string editorId_;
    BoundVolume bounds_;
    FormId owner_ = 0;
    std::int8_t rank_ = 0;
    std::int8_t minimumLevel_ = 0;
    std::int8_t maximumLevel_ = 0;
    std::uint8_t flags_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_eczn_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 97 with the factory. Safe to call more than once.
void register_eczn_form();
