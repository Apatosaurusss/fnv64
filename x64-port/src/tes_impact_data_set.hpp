#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// BGSImpactDataSet (IPDS, form type 95), the per-material table of impact effects referenced by weapons, projectiles,
// explosions, containers and creatures.
//
// Reference shape: TESForm + BGSPreloadable + BGSImpactData* ppImpactData[12], size 0x4c, with the array at +0x1c. The
// port keeps the decoded editor ID and the record's impact mappings as 32-bit FormIDs; it does not keep twelve live
// pointers, because a BGSImpactData* cannot be carried across the form store.
//
// Entry points: BGSImpactDataSet::BGSImpactDataSet 0x0058e810, ResetFormData/InitializeData 0x0058eb10, Load 0x0058ec00,
// InitItem 0x0058edd0, Save 0x0058ed50, GetImpactDataForMaterial 0x0058e9d0, CreateDefaultImpactDataSet 0x0058ea10,
// Copy 0x0058eb30, Compare 0x0058eb90 and QueueResourceLoad 0x0058ef10. GetImpactMaterialType is 0x0058e8f0.
//
// The constructor sets type 0x5f (95) and ResetFormData zeroes the twelve slots. Load's switch has only three cases:
//   EDID  C string                       SetEditorID_AtRuntime reads up to 0x200 bytes
//   OBND  12 bytes                       TESForm::readOBNDSubRecord; BGSImpactDataSet stores no bound member
//   DATA  impact mappings                read into ppImpactData
//
// There is no FULL, MODL, SCRI or OBND-owned field on this form; its 0x4c layout holds only the twelve BGSImpactData*
// links. Unknown tags are ignored because the reference switch has no default case.
//
// IPDS DATA is a packed sequence of 5-byte entries, in record order:
//   +0x00  uint8   material type (0 stone, 1 dirt, 2 grass, 3 glass, 4 metal, 5 wood, 6 organic, 7 cloth, 8 water,
//                  9 hollow metal, 10 organic bug, 11 organic glow)
//   +0x01  FormId  impact data (IPCT), little-endian 32-bit; null means no impact for that material
// The entry count is not stored; it is the chunk length divided by five. A DATA chunk that does not hold a whole
// number of entries is malformed, not a default. Entries from several DATA chunks accumulate in file order.
//
// ResetFormData's default is an empty table: every material maps to null. The port represents that as an empty vector;
// a missing material simply has no mapping.

// One IPDS DATA entry. The serialized entry is five bytes; the struct itself is not packed, so its in-memory size is
// whatever the compiler chooses.
struct ImpactSetMapping
{
    std::uint8_t materialType = 0;   // serialized +0x00
    FormId impactData = 0;           // serialized +0x01
};

// What an IPDS record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ImpactSetFields
{
    std::string editorId;                   // EDID
    std::vector<ImpactSetMapping> mappings; // twelve material slots (DATA), index = material type
    std::string error;
};

// Load's switch: EDID, OBND and DATA. Unknown tags are ignored, as the reference switch has no default case. Missing
// optional tags keep the defaults (empty editor ID, empty table). OBND is validated because its reader is unconditional,
// but its data has no owner on this form. A DATA chunk that ends mid-entry is an error rather than a default.
ImpactSetFields decode_impact_set(const std::uint8_t* payload, std::size_t size);

class BGSImpactDataSet final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 95;
    // IPDS DATA's serialized entry: one material byte plus a 32-bit FormID.
    static constexpr std::size_t kEntrySize = 5;
    // The reference's ppImpactData array has one slot per impact material.
    static constexpr std::size_t kMaterialCount = 12;

    BGSImpactDataSet() noexcept { set_form_type(kFormType); }
    explicit BGSImpactDataSet(ImpactSetFields fields);
    ~BGSImpactDataSet() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::vector<ImpactSetMapping>& mappings() const noexcept { return mappings_; }

private:
    std::string editorId_;
    std::vector<ImpactSetMapping> mappings_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_impact_set_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 95 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_impact_set_form();
