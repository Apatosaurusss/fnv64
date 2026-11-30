#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// BGSBodyPartData (BPTD, form type 87 = 0x57).
//
// Reference shape: TESForm, TESModel and BGSPreloadable, then fifteen BGSBodyPart pointers at +0x34 and the ragdoll
// pointer at +0x70; the reference asserts 0x74. The port keeps the values a plugin record supplies - editor ID, model
// path, full name and the body-part list - and lets the compiler choose the size.
//
// BGSBodyPartData::BGSBodyPartData is 0x005e4af0, ResetFormData 0x005e4c40, ClearData 0x005e4c70, InitItem 0x005e4c90,
// Load 0x005e4d80, ClearBodyParts 0x005e51b0 and GetValueByIndex 0x005e5130. Each part is a BGSBodyPart (0xb0 in the
// reference); BGSBodyPart::BGSBodyPart is 0x005e3af0, BGSBodyPart::Load 0x005e4100, BodyPartInfo::Initialize
// 0x005e3a00.
//
// The record starts a part with BPTN (Part Name, cstring) and its fixed data follows in BPND. BPNN/BPNT/BPNI are the
// node, VATS-target and IK-start names; NAM1/NAM4/NAM5 are the limb-replacement model, gore target and texture hashes;
// RAGA is the ragdoll FormID. None of those have a consumer in the data class yet, so they are skipped.

// One entry of the repeated body-part collection. The part name comes from BPTN; every other field is read from the
// 0x54-byte (84-byte) BPND block in file order:
//
//   +0x00 damage multiplier   float32
//   +0x04 flags               uint8   (0x01 severable, 0x02 IK data, 0x04 IK biped, 0x08 explodable,
//                                     0x10 IK head, 0x20 headtracking, 0x40 to-hit chance absolute)
//   +0x05 part type           uint8   (0 torso, 1-2 heads, 3-6 arms, 7-12 legs, 13 brain, 14 weapon)
//   +0x06 health percent      uint8
//   +0x07 actor value         int8    (-1 = none)
//   +0x08 to hit chance       uint8   (not retained)
//   +0x09 explosion chance    uint8   (percent)
//   +0x0a debris count        uint16  (not retained)
//   +0x0c explodable debris   FormId  (not retained)
//   +0x10 explodable explosion FormId (not retained)
//   +0x14 tracking max angle  float32 (not retained)
//   +0x18 debris scale        float32
//   +0x1c sev. debris count   int32   (not retained)
//   +0x20 sev. debris         FormId  (not retained)
//   +0x24 sev. explosion      FormId  (not retained)
//   +0x28 sev. debris scale   float32 (not retained)
//   +0x2c gore translate      float32[3] (not retained)
//   +0x38 gore rotation       float32[3] (not retained)
//   +0x44 sev. impact dataset FormId  (not retained)
//   +0x48 expl. impact dataset FormId (not retained)
//   +0x4c severable decal count  uint8 (not retained)
//   +0x4d explodable decal count uint8 (not retained)
//   +0x4e unused              uint8[2] (not retained)
//   +0x50 limb replacement scale float32 (not retained)
//
// Defaults are BodyPartInfo::Initialize's: multiplier 1, health 100, actor value -1, debris scale 1.
struct BodyPartFields
{
    std::string partName;                    // BPTN
    std::uint8_t flags = 0;                  // BPND +0x04
    std::uint8_t partType = 0;               // BPND +0x05
    std::uint8_t healthPercent = 100;        // BPND +0x06
    std::int8_t actorValue = -1;             // BPND +0x07
    float damageMultiplier = 1.0f;           // BPND +0x00
    std::uint8_t explosionChance = 0;        // BPND +0x09
    float debrisScale = 1.0f;                // BPND +0x18
};

// What a BPTD record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct BptdFields
{
    std::string editorId;                    // EDID
    std::string model;                       // MODL only
    std::string fullName;                    // FULL; not emitted by FNV BPTD records, so normally empty
    std::vector<BodyPartFields> bodyParts;   // BPTN + BPND, in record order
    std::string error;
};

// Load's switch keeps EDID, OBND, MODL/MODT and the part collections, and ends with RAGA. The port reads EDID, MODL,
// FULL (see above) and the BPTN/BPND part pairs; OBND and the model auxiliaries are skipped. A BPND shorter than its
// fixed 0x54-byte reader is a malformed record, not a default. Unknown tags are ignored, as the reference switch has no
// default case. A BPND without a preceding BPTN is the unnamed-part form and gets an empty name.
BptdFields decode_bptd(const std::uint8_t* payload, std::size_t size);

class BGSBodyPartData final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 87;

    BGSBodyPartData() noexcept { set_form_type(kFormType); }
    explicit BGSBodyPartData(BptdFields fields);
    ~BGSBodyPartData() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::vector<BodyPartFields>& body_parts() const noexcept { return bodyParts_; }
    std::size_t body_part_count() const noexcept { return bodyParts_.size(); }

    // Null when the index is out of range.
    const BodyPartFields* body_part(std::size_t index) const noexcept;

private:
    std::string editorId_;
    std::string model_;
    std::string fullName_;
    std::vector<BodyPartFields> bodyParts_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_bptd_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 87 with the factory. Safe to call more than once.
void register_bptd_form();
