#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND, shared with STAT

// TESObjectDOOR (form type 28).
//
// Reference shape: TESBoundAnimObject, TESFullName, TESModelTextureSwap, TESScriptableForm, TESMagicCasterForm,
// TESMagicTargetForm, BGSDestructibleObjectForm and BGSOpenCloseForm; the reference asserts 0x90 (TESObjectDOOR.h).
// The port keeps the values other subsystems read - model, bound volume, name, door flags, teleport data, script and
// the three sounds - and lets the compiler choose the size.
//
// TESObjectDOOR::Load is 0x005177f0, ResetFormData 0x005175d0, IsTeleportDoor 0x00518000, IsAutomaticDoor
// 0x00517fa0, IsFlag4Set 0x00517fd0, IsSlidingDoor 0x00518080, SetMinimalUse 0x00518030, Save 0x00517c30 and
// Compare 0x00517e70. OBND reuses BoundVolume, whose radius is TESBoundObject::GetBoundSize (0x0050ebf0).

// DODT is the port's destination block. TESObjectDOOR::Load has no DODT case: the reference keeps the destination
// in TeleportableReference, filled by TeleportableReference::Load (0x0043a4e0) from chunk XTEL (0x4c455458) as a
// 32-byte DoorTeleportLoadData (teleportdata_types_DoorTeleportData.h asserts sizeof 32):
//   0x00 TESObjectREFR* door     - the destination door, recorded here as TNAM
//   0x04 NiPoint3 position       - 3 floats
//   0x10 NiPoint3 rotation       - 3 floats
//   0x1c uint8 flags             - TeleportableReference::cFlags
//   0x1d 3 bytes padding
// Splitting that blob the way the record tags do, TNAM carries the leading FormId and DODT carries the remaining
// 28-byte tail: position at +0x00, rotation at +0x0c, flags at +0x18, three padding bytes. A DODT shorter than
// 28 bytes cannot fill the tail and is an error, matching the reference's unconditional 32-byte read.
struct DoorTeleportDestination
{
    std::array<float, 3> position{};   // DODT +0x00
    std::array<float, 3> rotation{};   // DODT +0x0c
    std::uint8_t flags = 0;            // DODT +0x18 (TeleportableReference::cFlags)
    bool present = false;              // DODT was supplied
};

// What a DOOR record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct DoorFields
{
    std::string editorId;                  // EDID
    std::string model;                     // MODL; MODT/MODD/MOSD/MODS are model data, never paths
    BoundVolume bounds;                    // OBND, 12 bytes as TESBoundObject::LoadBoundData (0x0050e810)
    std::string fullName;                  // FULL
    std::uint8_t flags = 0;                // FNAM; cFlags at +0x84 (one byte)
    FormId teleportDestination = 0;        // TNAM; the first target, 0 when absent
    std::vector<FormId> teleportTargets;   // every TNAM in file order (m_kRandomTeleportTargets)
    DoorTeleportDestination destination;   // DODT; see the layout note above
    FormId script = 0;                     // SCRI; TESScriptableForm::m_pFormScript
    FormId openSound = 0;                  // SNAM; m_pOpenSound (+0x78)
    FormId closeSound = 0;                 // ANAM; m_pSecondarySound (+0x7c)
    FormId loopingSound = 0;               // BNAM; m_pLoopingSound (+0x80)
    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL/MODT/MODD/MOSD/MODS, MODS, SCRI, DEST/DSTD (dropped until the destruction
// component exists), SNAM, ANAM, BNAM, FNAM and TNAM, which is repeatable and appends to the random-teleport list.
// DODT is the port's destination tag (layout above). Unknown tags are ignored, as the reference switch has no default
// case; missing optional tags keep their defaults; a fixed-size chunk shorter than its reader is an error.
DoorFields decode_door(const std::uint8_t* payload, std::size_t size);

class TESObjectDOOR : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 28;
    TESObjectDOOR() noexcept { set_form_type(kFormType); }
    explicit TESObjectDOOR(DoorFields fields);
    ~TESObjectDOOR() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::uint8_t flags() const noexcept { return flags_; }
    FormId teleport_destination() const noexcept { return teleportDestination_; }
    const std::vector<FormId>& teleport_targets() const noexcept { return teleportTargets_; }
    const DoorTeleportDestination& destination() const noexcept { return destination_; }
    FormId script() const noexcept { return script_; }
    FormId open_sound() const noexcept { return openSound_; }
    FormId close_sound() const noexcept { return closeSound_; }
    FormId looping_sound() const noexcept { return loopingSound_; }

    // TESObjectDOOR::IsTeleportDoor (0x00518000), IsAutomaticDoor (0x00517fa0) and IsSlidingDoor (0x00518080)
    // all test cFlags directly; SetMinimalUse (0x00518030) flips the same 0x08 bit.
    bool is_teleport_door() const noexcept { return (flags_ & 0x08) != 0; }
    bool is_automatic_door() const noexcept { return (flags_ & 0x02) != 0; }
    bool is_sliding_door() const noexcept { return (flags_ & 0x10) != 0; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    std::uint8_t flags_ = 0;
    FormId teleportDestination_ = 0;
    std::vector<FormId> teleportTargets_;
    DoorTeleportDestination destination_;
    FormId script_ = 0;
    FormId openSound_ = 0;
    FormId closeSound_ = 0;
    FormId loopingSound_ = 0;
};

// The factory entry: decodes the record and constructs the object in place. Registers type 28.
FormBase* construct_door_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 28 with the factory. Idempotent in effect: a second call is refused by register_form_constructor.
void register_door_form();
