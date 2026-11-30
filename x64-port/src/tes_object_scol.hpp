#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/MSTT

// BGSStaticCollection (SCOL, form type 33).
//
// Reference shape: TESBoundObject (0x30) followed by TESModelTextureSwap (0x20). The PDB records the class as size
// 0x50 with no members of its own; the port keeps the record values other subsystems read - the editor ID, the model
// path, the bound volume and the record's placed-object list - and lets the compiler choose the size.
//
// BGSStaticCollection::BGSStaticCollection is 0x004fe260 (sets type 0x21/33), LoadForm 0x004fe390, InitItem
// 0x004fe560, Save 0x004fe520, Copy 0x004fe5a0, Compare 0x004fe5e0 and ClearData 0x0052d240. OBND reuses BoundVolume
// (TESBoundObject::LoadBoundData, 0x0050e810, reads exactly 12 bytes; GetBoundSize is 0x0050ebf0).
//
// LoadForm's switch is EDID, OBND, MODL/MODD/MOSD/MODT (TESModel::LoadModelData), MODS
// (TESModelTextureSwap::UnpackTextureSwapChunkData) and has no default case, so unknown tags are skipped.
//
// The SCOL record itself is EDID, OBND, MODL and repeated [ONAM, DATA] parts (xEdit wbRecord SCOL):
//   - ONAM is one 4-byte FormID naming the STAT base object for the part.
//   - DATA is an array of 28-byte placements, laid out as
//       +0x00 float Position X, Y, Z
//       +0x0c float Rotation X, Y, Z   (radians on disk; the editor shows degrees)
//       +0x18 float Scale
// The reconstructed LoadForm switch has no ONAM/DATA case; the port decodes them because they are the collection's
// placed-object list, and a collection without it has no parts. Each placement carries the ONAM of its part, so the
// list keeps record order even when one part holds several placements.

// One placed object: the ONAM of its part plus the DATA transform.
struct ScolPlacement
{
    FormId baseObject = 0;                      // ONAM: the STAT this placement instantiates
    float position[3] = {0.0f, 0.0f, 0.0f};     // DATA +0x00
    float rotation[3] = {0.0f, 0.0f, 0.0f};     // DATA +0x0c, radians
    float scale = 1.0f;                         // DATA +0x18
};

// What a SCOL record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ScolFields
{
    std::string editorId;                      // EDID
    std::string model;                         // MODL only
    BoundVolume bounds;                        // OBND
    std::vector<ScolPlacement> placedObjects;  // ONAM + DATA, in record order
    std::string error;
};

// LoadForm's walk plus the record's parts: EDID, OBND, MODL, ONAM and DATA. Unknown tags are ignored, as the reference
// switch has no default case. A fixed-size chunk shorter than its reader is an error rather than a default: OBND needs
// 12 bytes, ONAM 4, and DATA must be a non-empty whole number of 28-byte placements.
ScolFields decode_scol(const std::uint8_t* payload, std::size_t size);

class BGSStaticCollection : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 33;
    BGSStaticCollection() noexcept { set_form_type(kFormType); }
    explicit BGSStaticCollection(ScolFields fields);
    ~BGSStaticCollection() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::vector<ScolPlacement>& placed_objects() const noexcept { return placedObjects_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::vector<ScolPlacement> placedObjects_;
};

// The factory entry: decodes the record and constructs the object in place. Registers type 33.
FormBase* construct_scol_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 33 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_scol_form();
