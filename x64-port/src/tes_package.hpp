#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_script_form.hpp" // ScriptHeader, the 20-byte SCHR payload

// TESPackage (PACK, form type 73). The reference class is 0x80 bytes and the factory table records that size; the port
// keeps the values a plugin record supplies and lets the compiler choose the size.
//
// Addresses: constructor 0x006707c0, ResetFormData 0x006709d0, Load 0x00673a40, Save 0x006738b0,
// SetPackageType 0x00670fc0, PACKAGE_DATA::Endian 0x00670760. The condition chunks reach TESCondition::Load
// 0x00680960 and TESConditionItem::Load 0x00681950.
//
// Load's switch (no default case, so an unknown tag is skipped):
//   EDID 0x44494445  editor ID; the chunk is handed to a C-string consumer
//   OBND 0x444e424f  TESPackage::LoadBounds; 12-byte bound volume, kept raw because TESPackage owns no bound-data
//                    member
//   PKDT 0x54444b50  PACKAGE_DATA, exactly 12 bytes:
//                      +0 uint32 package flags (PackData / uiPackageFlags)
//                      +4 uint8  package type (eType; ResetFormData stores 0xff)
//                      +5 uint8  unused
//                      +6 uint16 behavior flags (usFOBehaviorFlags)
//                      +8 uint32 specific flags (specificFlags)
//   PLDT 0x54444c50  12 bytes: int32 type, FormID object, int32 radius (primary package location)
//   PLD2 0x32444c50  the same 12-byte record; type-specific and may repeat
//   PKDD 0x44444b50  24-byte PACK_DIALOGUE_DATA: six 32-bit words (PkgDialogueRecord unk00..unk14)
//   PKFD 0x44464b50  4-byte find data (PkgFindRecord::value)
//   PKE2 0x32454b50  4-byte escort data (PkgEscortRecord::value)
//   PKW2 0x32574b50  20-byte wander data: five 32-bit words (PkgWanderRecord2 unk00..unk10)
//   PKW3 0x33574b50  24-byte wander data: six 32-bit words (PkgWanderRecord3 unk00..unk14)
//   PKPT 0x54504b50  2-byte patrol data (PkgPatrolRecord::value)
//   PSDT 0x54445350  8-byte schedule: int32 time, int32 duration (PkgScheduleRecord)
//   PTDT 0x54445450  16 bytes: int32 type, FormID object, int32 count, uint32 unknown (primary target)
//   PTD2 0x32445450  the same 16-byte record; type-specific
//   CNAM 0x4d414e43  4-byte combat style FormID; TESPackage::FUN_00673400 stores the resolved pointer
//   CTDA 0x41445443  28-byte TESConditionItem; repeated, record order, kept raw
//   IDLF 0x464c4449  1-byte idle flags (BGSIdleCollection::cIdleFlags)
//   IDLC 0x434c4449  idle count: a 1-byte chunk is copied as a byte, otherwise four bytes are read and the low byte
//                    kept. A non-zero count allocates that many zeroed FormID slots
//   IDLA 0x414c4449  count * 4-byte FormID array. The reference copies it only when the chunk size equals count * 4;
//                    any other size is ignored rather than zero-filled
//   IDLT 0x544c4449  4-byte idle-check timer (float)
//   IDLB 0x424c4449  accepted by BGSIdleCollection::Load but has no case: creates the collection if needed and reads
//   IDLN 0x4e4c4449  nothing. Kept as a presence-only idle tag here
//   POBA 0x41424f50  begin event action: nested INAM (4-byte idle FormID), SCHR (20-byte result-script header), SCDA
//   POEA 0x41454f50  (compiled script bytes, verbatim), SCTX (source text) and TNAM (4-byte topic FormID). TNAM ends
//   POCA 0x41434f50  the event block, exactly as PackageEventAction::Load does. The end/change tags use the same layout
//
// The PKxx chunks all replace the reference's single PkgData pointer, so the last one of each family wins; the port
// keeps one value per family plus a present flag rather than modelling the polymorphic PkgData tree.
//
// Fixed-size chunks follow the engine's GetChunkData: a short chunk keeps its leading bytes and zero-fills the rest
// (retail PACK records carry 8-byte PKDT and 20-byte CTDA chunks), and a longer chunk is truncated. IDLA is the
// exception described above. Broken subrecord framing, including inside a POBA/POEA/POCA block, is an error. Load
// calls SetPackageType before copying the raw PACKAGE_DATA block, so the stored type is the authored byte, not
// SetPackageType's 17 -> 0 remap.
//
// SCTX 0x58544353 is not a case in PackageEventAction::Load; the reference drops the source text. The audit asked for
// it, so the port keeps the text but no runtime code consumes it.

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

// OBND's wire size. TESPackage is not a TESBoundObject, so the bytes are kept raw rather than as a BoundVolume.
inline constexpr std::size_t kPackageBoundDataBytes = 12;

// PKDD: PACK_DIALOGUE_DATA, six 32-bit words (PkgDialogueRecord unk00..unk14).
struct PackageDialogueData
{
    static constexpr std::size_t kSerializedBytes = 24;

    std::array<std::uint32_t, 6> words{};
};
static_assert(sizeof(PackageDialogueData) == PackageDialogueData::kSerializedBytes, "PKDD is 24 bytes");

// PKFD: PkgFindRecord, one 32-bit value.
struct PackageFindData
{
    static constexpr std::size_t kSerializedBytes = 4;

    std::uint32_t value = 0;
};
static_assert(sizeof(PackageFindData) == PackageFindData::kSerializedBytes, "PKFD is 4 bytes");

// PKE2: PkgEscortRecord, one 32-bit value.
struct PackageEscortData
{
    static constexpr std::size_t kSerializedBytes = 4;

    std::uint32_t value = 0;
};
static_assert(sizeof(PackageEscortData) == PackageEscortData::kSerializedBytes, "PKE2 is 4 bytes");

// PKW2: PkgWanderRecord2, five 32-bit words.
struct PackageWanderData2
{
    static constexpr std::size_t kSerializedBytes = 20;

    std::array<std::uint32_t, 5> words{};
};
static_assert(sizeof(PackageWanderData2) == PackageWanderData2::kSerializedBytes, "PKW2 is 20 bytes");

// PKW3: PkgWanderRecord3, six 32-bit words.
struct PackageWanderData3
{
    static constexpr std::size_t kSerializedBytes = 24;

    std::array<std::uint32_t, 6> words{};
};
static_assert(sizeof(PackageWanderData3) == PackageWanderData3::kSerializedBytes, "PKW3 is 24 bytes");

// PKPT: PkgPatrolRecord, one 16-bit value.
struct PackagePatrolData
{
    static constexpr std::size_t kSerializedBytes = 2;

    std::uint16_t value = 0;
};
static_assert(sizeof(PackagePatrolData) == PackagePatrolData::kSerializedBytes, "PKPT is 2 bytes");

// PSDT: PkgScheduleRecord, two 32-bit words. ResetFormData copies an empty DurationData, i.e. both words zero.
struct PackageSchedule
{
    static constexpr std::size_t kSerializedBytes = 8;

    std::int32_t time = 0;     // +0
    std::int32_t duration = 0; // +4
};
static_assert(sizeof(PackageSchedule) == PackageSchedule::kSerializedBytes, "PSDT is 8 bytes");

// The IDL* family feeds BGSIdleCollection. The reference creates the collection on the first of these tags, so
// `present` records that a collection exists even when only IDLB/IDLN (which load nothing) supplied it.
struct PackageIdleCollection
{
    bool present = false;
    std::uint8_t flags = 0;            // IDLF, cIdleFlags
    std::uint8_t count = 0;            // IDLC, cIdleCount (the low byte of the four-byte form)
    float timer = 0.0f;                // IDLT, fTimerCheckForIdle
    std::vector<FormId> idles;         // IDLA, only when the chunk is exactly count * 4 bytes
};

// One POBA/POEA/POCA event action (PackageEventAction::Load, 0x0067dd20). TNAM terminates the nested block.
struct PackageEventAction
{
    bool present = false;
    FormId idle = 0;                       // INAM
    ScriptHeader scriptHeader;             // SCHR, 20 bytes, zero-filled when short
    std::vector<std::uint8_t> scriptData;  // SCDA, compiled bytes verbatim
    std::string scriptSource;              // SCTX; not read by the reference, kept as text
    FormId topic = 0;                      // TNAM
};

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

    std::array<std::uint8_t, kPackageBoundDataBytes> boundData{}; // OBND, raw
    bool hasBoundData = false;

    PackageDialogueData dialogueData;           // PKDD, last chunk wins
    bool hasDialogueData = false;
    PackageFindData findData;                   // PKFD, last chunk wins
    bool hasFindData = false;
    PackageEscortData escortData;               // PKE2, last chunk wins
    bool hasEscortData = false;
    PackageWanderData2 wanderData2;             // PKW2, last chunk wins
    bool hasWanderData2 = false;
    PackageWanderData3 wanderData3;             // PKW3, last chunk wins
    bool hasWanderData3 = false;
    PackagePatrolData patrolData;               // PKPT, last chunk wins
    bool hasPatrolData = false;
    PackageSchedule schedule;                   // PSDT, last chunk wins
    bool hasSchedule = false;
    FormId combatStyle = 0;                     // CNAM
    bool hasCombatStyle = false;

    PackageIdleCollection idleCollection;       // IDLF/IDLC/IDLA/IDLT/IDLB/IDLN
    PackageEventAction onBegin;                 // POBA
    PackageEventAction onEnd;                   // POEA
    PackageEventAction onChange;                // POCA

    std::string error;
};

// Decodes the fields above. See the tag table in the comment block for the exact sizes. Unknown tags are skipped.
// Short fixed-size chunks are zero-filled; IDLA is read only at its exact size; broken subrecord framing is an error.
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

    const std::array<std::uint8_t, kPackageBoundDataBytes>& bound_data() const noexcept { return boundData_; }
    bool has_bound_data() const noexcept { return hasBoundData_; }

    const PackageDialogueData& dialogue_data() const noexcept { return dialogueData_; }
    bool has_dialogue_data() const noexcept { return hasDialogueData_; }
    const PackageFindData& find_data() const noexcept { return findData_; }
    bool has_find_data() const noexcept { return hasFindData_; }
    const PackageEscortData& escort_data() const noexcept { return escortData_; }
    bool has_escort_data() const noexcept { return hasEscortData_; }
    const PackageWanderData2& wander_data2() const noexcept { return wanderData2_; }
    bool has_wander_data2() const noexcept { return hasWanderData2_; }
    const PackageWanderData3& wander_data3() const noexcept { return wanderData3_; }
    bool has_wander_data3() const noexcept { return hasWanderData3_; }
    const PackagePatrolData& patrol_data() const noexcept { return patrolData_; }
    bool has_patrol_data() const noexcept { return hasPatrolData_; }
    const PackageSchedule& schedule() const noexcept { return schedule_; }
    bool has_schedule() const noexcept { return hasSchedule_; }
    FormId combat_style() const noexcept { return combatStyle_; }
    bool has_combat_style() const noexcept { return hasCombatStyle_; }

    const PackageIdleCollection& idle_collection() const noexcept { return idleCollection_; }
    const PackageEventAction& on_begin() const noexcept { return onBegin_; }
    const PackageEventAction& on_end() const noexcept { return onEnd_; }
    const PackageEventAction& on_change() const noexcept { return onChange_; }

private:
    std::string editorId_;
    PackageData data_;
    std::vector<PackageLocation> locations_;
    std::vector<PackageLocation> secondLocations_;
    std::vector<PackageTarget> targets_;
    std::vector<PackageTarget> secondTargets_;
    std::vector<ConditionBlob> conditions_;

    std::array<std::uint8_t, kPackageBoundDataBytes> boundData_{};
    bool hasBoundData_ = false;

    PackageDialogueData dialogueData_;
    bool hasDialogueData_ = false;
    PackageFindData findData_;
    bool hasFindData_ = false;
    PackageEscortData escortData_;
    bool hasEscortData_ = false;
    PackageWanderData2 wanderData2_;
    bool hasWanderData2_ = false;
    PackageWanderData3 wanderData3_;
    bool hasWanderData3_ = false;
    PackagePatrolData patrolData_;
    bool hasPatrolData_ = false;
    PackageSchedule schedule_;
    bool hasSchedule_ = false;
    FormId combatStyle_ = 0;
    bool hasCombatStyle_ = false;

    PackageIdleCollection idleCollection_;
    PackageEventAction onBegin_;
    PackageEventAction onEnd_;
    PackageEventAction onChange_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_package_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 73 with the factory. A second registration is refused by register_form_constructor.
void register_package_form();
