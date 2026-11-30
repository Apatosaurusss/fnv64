#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// BGSCameraPath (CPTH, form type 92).
//
// Reference shape: TESForm at +0x00 (0x18), PerkEntryConditionSet Conditions at +0x18 (8), BSSimpleList<BGSCameraShot*>
// ShotList at +0x20 (8), CameraShotData data at +0x28 (1), three padding bytes, NiFormArray* pChildPaths at +0x2c,
// BGSCameraPath* pParentPath at +0x30 and BGSCameraPath* pPrevPath at +0x34; the reference asserts 0x38. The port
// keeps the values a plugin record supplies and lets the compiler choose the size. FormIDs stay file-local, as in every
// other port decoder.
//
// Entry points: constructor 0x0058a380, ResetFormData 0x0058a620, Load 0x0058a9e0, ClearData 0x0058a650,
// InitItem 0x0058ad90, InitParents 0x0058aef0, Save 0x0058ac10, Compare 0x0058a750, destructor 0x0058a450,
// CreateDuplicateForm 0x0058a870, CreateChildArray 0x0058b350, FixNextPaths 0x0058b190,
// GetCameraPathToPlay 0x0058b510. The flag queries are IsFlag2Set 0x0058b4f0, IsFlag80Set 0x0058b470,
// GetZoomDefault 0x0058b4a0 and GetZoomDisable 0x0058b4d0.
//
// Load rejects a form whose type is not 92 (0x5c), then runs this switch until GetChunkID() returns zero:
//   EDID 0x44494445  editor ID; GetChunkData(editorID, 512). A chunk longer than 512 bytes is truncated to 511 bytes
//                    plus a forced terminator; a shorter chunk is copied whole and the port stops at its first NUL.
//   OBND 0x444e424f  12-byte bound volume; dropped. BGSCameraPath has no TESBoundObject base to hold it.
//   DATA 0x41544144  ReadTypedData(&data, 1); exactly 1 byte, CameraShotData::cFlags.
//   CTDA 0x41445443  PerkEntryConditionSet::Load (0x00680960) -> TESConditionItem::Load (0x00681950); one 28-byte
//                    TESConditionItem per chunk, appended in record order. The +0x18 dword is the run-on reference
//                    link (a file-local FormID); it is kept raw and is not remapped or resolved.
//   SNAM 0x4d414e53  uint32 camera-shot FormID; AddTail, so the chunk may repeat. This is the shot list.
//   ANAM 0x4d414e41  uint32 parent path FormID and uint32 previous path FormID in one 8-byte chunk. Load memsets eight
//                    bytes first, reads eight, then assigns pParentPath and pPrevPath and registers the path with the
//                    manager. A later ANAM replaces both values.
//
// Every fixed-width reader goes through GetChunkData: a short chunk keeps its leading bytes and zero-fills the rest.
// CTDA's target is a fresh zeroed TESConditionItem, and ANAM is memset before the read, so both zero-fill explicitly.
// A longer chunk contributes its leading bytes. Broken subrecord framing (a cut header, a declared size past the
// payload, a stray extended size) is an error rather than a partial record.
//
// Dropped: OBND, pChildPaths (a runtime array built by CreateChildArray and InitParents, never serialized), the
// manager registration in ANAM, the default-path removal at the top of Load, and InitItem's shot-FormID remap and
// missing-shot warnings. Unknown tags are skipped, as the reference switch has no default case.

// One raw 28-byte TESConditionItem image. Layout: +0 flags, +4 comparison value/global (raw bits), +8 function code,
// +0x0c first parameter, +0x10 second parameter, +0x14 run-on object type, +0x18 run-on reference link (FormID).
using CameraPathCondition = std::array<std::uint8_t, 28>;
static_assert(sizeof(CameraPathCondition) == 28, "CTDA is a 28-byte TESConditionItem");

// What a CPTH record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct CameraPathFields
{
    std::string editorId;                              // EDID
    std::uint8_t flags = 0;                            // DATA +0x00; CameraShotData::cFlags (ResetFormData clears it)
    std::vector<FormId> cameraShots;                   // SNAM, in record order
    FormId parentPath = 0;                             // ANAM first dword; pParentPath
    FormId previousPath = 0;                           // ANAM second dword; pPrevPath
    std::vector<CameraPathCondition> conditions;       // CTDA, in record order

    std::string error;
};

// Load's switch: EDID, DATA, CTDA, SNAM and ANAM. OBND and unknown tags are ignored. Missing optional tags keep the
// ResetFormData defaults (zero flags and no parent/previous links); short fixed-width chunks zero-fill.
CameraPathFields decode_camera_path(const std::uint8_t* payload, std::size_t size);

class BGSCameraPath : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 92;

    // Serialized widths of the fixed-size members.
    static constexpr std::size_t kEditorIdBytes = 512;   // GetChunkData(editorID, 512)
    static constexpr std::size_t kDataBytes = 1;         // CameraShotData::cFlags
    static constexpr std::size_t kShotIdBytes = 4;       // SNAM
    static constexpr std::size_t kParentLinkBytes = 8;   // ANAM: parent, previous
    static constexpr std::size_t kConditionBytes = 28;   // CTDA / TESConditionItem

    BGSCameraPath() noexcept { set_form_type(kFormType); }
    explicit BGSCameraPath(CameraPathFields fields);
    ~BGSCameraPath() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    std::uint8_t flags() const noexcept { return flags_; }
    const std::vector<FormId>& camera_shots() const noexcept { return cameraShots_; }
    FormId parent_path() const noexcept { return parentPath_; }
    FormId previous_path() const noexcept { return previousPath_; }
    const std::vector<CameraPathCondition>& conditions() const noexcept { return conditions_; }

    // IsFlag2Set, IsFlag80Set, GetZoomDefault and GetZoomDisable read bits of cFlags.
    bool is_flag2_set() const noexcept { return (flags_ & 2) != 0; }
    bool is_flag80_set() const noexcept { return (flags_ & 0x80) != 0; }
    bool zoom_default() const noexcept { return (flags_ & 3) == 0; }
    bool zoom_disable() const noexcept { return (flags_ & 1) != 0; }

private:
    std::string editorId_;
    std::uint8_t flags_ = 0;
    std::vector<FormId> cameraShots_;
    FormId parentPath_ = 0;
    FormId previousPath_ = 0;
    std::vector<CameraPathCondition> conditions_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_camera_path_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 92 with the factory. Safe to call more than once.
void register_camera_path_form();
