#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESPackage (PACK, form type 73). The reference class is 0x80 bytes and the factory table records that size; the port
// keeps the values a plugin record supplies and lets the compiler choose the size.
//
// Addresses: constructor 0x006707c0, ResetFormData 0x006709d0, Load 0x00673a40, Save 0x006738b0,
// SetPackageType 0x00670fc0, PACKAGE_DATA::Endian 0x00670760. The condition chunks reach TESCondition::Load
// 0x00680960 and TESConditionItem::Load 0x00681950.
//
// Load's switch (no default case, so an unknown tag is skipped):
//   EDID 0x44494445  editor ID; the chunk is handed to a C-string consumer
//   OBND 0x444e424f  12-byte bound volume; dropped
//   PKDT 0x54444b50  PACKAGE_DATA, exactly 12 bytes:
//                      +0 uint32 package flags (PackData / uiPackageFlags)
//                      +4 uint8  package type (eType; ResetFormData stores 0xff)
//                      +5 uint8  unused
//                      +6 uint16 behavior flags (usFOBehaviorFlags)
//                      +8 uint32 specific flags (specificFlags)
//   PLDT 0x54444c50  12 bytes: int32 type, FormID object, int32 radius (primary package location)
//   PLD2 0x32444c50  the same 12-byte record; type-specific and may repeat
//   PTDT 0x54445450  16 bytes: int32 type, FormID object, int32 count, uint32 unknown (primary target)
//   PTD2 0x32445450  the same 16-byte record; type-specific
//   CTDA 0x41445443  28-byte TESConditionItem; repeated, record order, kept raw
//
// Dropped: PKDD dialogue data (24), PKFD find data (4), PKE2 escort data (4), PKW2 wander data (20), PKW3 wander data
// (24), PKPT patrol data (2), PSDT schedule (8), CNAM combat style (4), IDLA/IDLB/IDLC/IDLF/IDLN/IDLT idles, and the
// POBA/POEA/POCA begin/end/change event blocks. Those payloads belong to the package-data subclasses and the runtime
// event objects, not to this data class.
//
// Fixed-size chunks follow the engine's GetChunkData: a short chunk keeps its leading bytes and zero-fills the rest
// (retail PACK records carry 8-byte PKDT and 20-byte CTDA chunks), and a longer chunk is truncated. Broken subrecord
// framing is an error. Load calls SetPackageType before copying the raw PACKAGE_DATA block, so the stored type is the
// authored byte, not SetPackageType's 17 -> 0 remap.

// One raw 28-byte TESConditionItem (CTDA) image.
using ConditionBlob = std::array<std::uint8_t, 28>;

// The serialized PACKAGE_DATA block (PKDT), 12 bytes in both the file and the reference object.
struct PackageData
{
    static constexpr std::size_t kSerializedBytes = 12;
    static constexpr std::uint8_t kDefaultType = 0xff;

    std::uint32_t packageFlags = 0;              // +0x00 PackData / uiPackageFlags
    std::uint8_t type = kDefaultType;            // +0x04 eType; 0xff is the unset package type
    std::uint8_t unused = 0;                     // +0x05 padding byte, copied but not interpreted
    std::uint16_t behaviorFlags = 0;             // +0x06 usFOBehaviorFlags
    std::uint32_t specificFlags = 0;             // +0x08 specificFlags
};
static_assert(sizeof(PackageData) == PackageData::kSerializedBytes, "PKDT is a 12-byte block");

// One PLDT/PLD2 payload, in file order: type, object, radius.
struct PackageLocation
{
    static constexpr std::size_t kSerializedBytes = 12;

    std::int32_t type = 0;    // +0 location type
    FormId object = 0;        // +4 referenced object or cell
    std::int32_t radius = 0;  // +8 radius
};
static_assert(sizeof(PackageLocation) == PackageLocation::kSerializedBytes, "PLDT/PLD2 are 12-byte records");

// One PTDT/PTD2 payload, in file order: type, object, count, then the word the reference keeps as a float.
struct PackageTarget
{
    static constexpr std::size_t kSerializedBytes = 16;

    std::int32_t type = 0;     // +0 target type
    FormId object = 0;         // +4 referenced object
    std::int32_t count = 0;    // +8 count
    std::uint32_t unknown = 0; // +12 unk0C, a float in TESPackage::TargetData; kept as raw bits
};
static_assert(sizeof(PackageTarget) == PackageTarget::kSerializedBytes, "PTDT/PTD2 are 16-byte records");

// What a PACK record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct PackageFields
{
    std::string editorId;                       // EDID
    PackageData data;                           // PKDT; constructor defaults from ResetFormData
    std::vector<PackageLocation> locations;     // PLDT, record order
    std::vector<PackageLocation> secondLocations; // PLD2, record order (may repeat)
    std::vector<PackageTarget> targets;         // PTDT, record order
    std::vector<PackageTarget> secondTargets;   // PTD2, record order (may repeat)
    std::vector<ConditionBlob> conditions;      // CTDA, 28 bytes each, record order
    std::string error;
};

// Decodes the fields above. See the tag table in the comment block for the exact sizes. Unknown tags are skipped.
// Short fixed-size chunks are zero-filled; broken subrecord framing is an error.
PackageFields decode_package(const std::uint8_t* payload, std::size_t size);

class TESPackage final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 73;
    static constexpr std::size_t kDataBytes = PackageData::kSerializedBytes;

    TESPackage() noexcept { set_form_type(kFormType); }
    explicit TESPackage(PackageFields fields);
    ~TESPackage() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const PackageData& data() const noexcept { return data_; }

    std::uint32_t package_flags() const noexcept { return data_.packageFlags; }
    std::uint8_t package_type() const noexcept { return data_.type; }
    std::uint16_t behavior_flags() const noexcept { return data_.behaviorFlags; }
    std::uint32_t specific_flags() const noexcept { return data_.specificFlags; }

    const std::vector<PackageLocation>& locations() const noexcept { return locations_; }
    const std::vector<PackageLocation>& second_locations() const noexcept { return secondLocations_; }
    const std::vector<PackageTarget>& targets() const noexcept { return targets_; }
    const std::vector<PackageTarget>& second_targets() const noexcept { return secondTargets_; }
    const std::vector<ConditionBlob>& conditions() const noexcept { return conditions_; }

private:
    std::string editorId_;
    PackageData data_;
    std::vector<PackageLocation> locations_;
    std::vector<PackageLocation> secondLocations_;
    std::vector<PackageTarget> targets_;
    std::vector<PackageTarget> secondTargets_;
    std::vector<ConditionBlob> conditions_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_package_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 73 with the factory. A second registration is refused by register_form_constructor.
void register_package_form();
