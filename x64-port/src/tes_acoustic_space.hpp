#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI/ECZN

class FormRegistry;

// BGSAcousticSpace (ASPC, form type 14 = 0x0e).
//
// Reference shape (include/BGSAcousticSpace.h): TESBoundObject, then bool bIsInterior +0x30, five TESSound* at
// +0x34..+0x44, TESRegion* pSoundRegion +0x48, CELL_ENVIRO_TYPE eEnvType +0x4c and int iWallaPop +0x50; the
// reference asserts 0x54. The port keeps the decoded values and lets the compiler choose the class size. The sound
// and region members are FormIDs, not pointers: InitItem's RemapFormIDForFile/dynamic_cast resolution (0x005899f0)
// is runtime state that belongs to the form registry, not to the record.
//
// Addresses: ctor 0x005898c0, ResetFormData 0x00589980, InitItem 0x005899f0, Load 0x00589d30, Save 0x00589f70,
// Copy 0x0058a120, Compare 0x0058a220. The constructor calls ResetFormData, so the defaults below are what an
// untouched form holds: no sounds, no region, wallaPop 0, interior true, environment Default.

// CELL_ENVIRO_TYPE (include/BGSAcousticSpace.h), the ANAM word. The record field is 32 bits, so the enum is
// fixed-width rather than a byte enum.
enum class CellEnvironmentType : std::uint32_t
{
    None = 0,
    Default = 1,
    Generic = 2,
    PaddedCell = 3,
    Room = 4,
    Bathroom = 5,
    LivingRoom = 6,
    StoneRoom = 7,
    Auditorium = 8,
    ConcertHall = 9,
    Cave = 10,
    Arena = 11,
    Hangar = 12,
    CarpetedHallway = 13,
    Hallway = 14,
    StoneCorridor = 15,
    Alley = 16,
    Forest = 17,
    City = 18,
    Mountains = 19,
    Quarry = 20,
    Plain = 21,
    ParkingLot = 22,
    SewerPipe = 23,
    Underwater = 24,
    SmallRoom = 25,
    MediumRoom = 26,
    LargeRoom = 27,
    MediumHall = 28,
    LargeHall = 29,
    Plate = 30,
};

inline constexpr std::uint32_t kCellEnvironmentTypeCount = 31;

// What an ASPC record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct AcousticSpaceFields
{
    std::string editorId;   // EDID
    BoundVolume bounds;     // OBND, read by TESBoundObject::readOBNDSubRecord
    FormId dawnSound = 0;   // SNAM, first entry  (+0x34, SetDawnSound)
    FormId noonSound = 0;   // SNAM, second entry (+0x38, SetNoonSound)
    FormId duskSound = 0;   // SNAM, third entry  (+0x3c, SetDuskSound)
    FormId nightSound = 0;  // SNAM, fourth entry (+0x40, SetNightSound)
    FormId wallaSound = 0;  // SNAM, fifth entry  (+0x44, SetWallaSound)
    std::int32_t wallaPop = 0;                                          // WNAM, +0x50 (iWallaPop)
    FormId region = 0;                                                  // RDAT, +0x48 (pSoundRegion)
    CellEnvironmentType environmentType = CellEnvironmentType::Default; // ANAM, +0x4c (eEnvType)
    bool interior = true;                                               // INAM, +0x30 (bIsInterior)
    std::string error;
};

// BGSAcousticSpace::Load's switch: EDID, OBND, SNAM, WNAM, RDAT, ANAM, INAM.
//
// Widths: OBND 12 (two ShortPoint3), SNAM/WNAM/RDAT/ANAM/INAM 4 each; EDID is a C string. SNAM entries are assigned
// by position: 1 dawn, 2 noon, 3 dusk, 4 night, 5 walla, and the reference's else branch puts every later entry
// back on dawn. EDID is read through GetChunkData(buffer, 0x200) but, like the other strings in the port, is decoded
// from the chunk without truncating at 0x1ff.
//
// Unknown tags are ignored, as the reference has no default case. TESFile::GetChunkData copies only as many bytes as
// the chunk holds and leaves the rest of the destination as the caller initialised it, so a short fixed-width chunk
// is a smaller value, not a malformed record: the port zero-fills the remaining bytes. Broken subrecord framing
// (truncated header, size past the payload) is an error.
AcousticSpaceFields decode_acoustic_space(const std::uint8_t* payload, std::size_t size);

struct AcousticSpaceInitResult
{
    std::size_t missingSounds = 0;
    bool missingRegion = false;
    bool alreadyInitialized = false;
    std::string error;
};

class BGSAcousticSpace final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 14;
    BGSAcousticSpace() noexcept { set_form_type(kFormType); }
    explicit BGSAcousticSpace(AcousticSpaceFields fields);
    ~BGSAcousticSpace() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    FormId dawn_sound() const noexcept { return dawnSound_; }
    FormId noon_sound() const noexcept { return noonSound_; }
    FormId dusk_sound() const noexcept { return duskSound_; }
    FormId night_sound() const noexcept { return nightSound_; }
    FormId walla_sound() const noexcept { return wallaSound_; }
    std::int32_t walla_pop() const noexcept { return wallaPop_; }
    FormId region() const noexcept { return region_; }
    CellEnvironmentType environment_type() const noexcept { return environmentType_; }
    bool interior() const noexcept { return interior_; }
    // InitItem fixups resolve FormIDs through the live registry; IDs must already use active load-order values.
    AcousticSpaceInitResult init_item(FormRegistry& registry);

private:
    std::string editorId_;
    BoundVolume bounds_;
    FormId dawnSound_ = 0;
    FormId noonSound_ = 0;
    FormId duskSound_ = 0;
    FormId nightSound_ = 0;
    FormId wallaSound_ = 0;
    std::int32_t wallaPop_ = 0;
    FormId region_ = 0;
    CellEnvironmentType environmentType_ = CellEnvironmentType::Default;
    bool interior_ = true;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_acoustic_space_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 14 with the factory. Safe to call more than once, but register_form_constructor refuses a duplicate.
void register_acoustic_space_form();
