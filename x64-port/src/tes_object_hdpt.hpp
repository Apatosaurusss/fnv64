#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI

// BGSHeadPart (HDPT, form type 9).
//
// Reference shape: TESForm, TESFullName and TESModelTextureSwap, then the flag byte and the extra-part list; the
// reference asserts 0x50, with cFlags at +0x40 and ExtraParts at +0x48. The port keeps the values a plugin record
// supplies - editor ID, model path, bound volume, full name, the part flags/type, the extra parts and the texture
// set - and lets the compiler choose the size.
//
// BGSHeadPart::BGSHeadPart is 0x005e72c0, ResetFormData 0x005e7440, Load_005e7530 0x005e7530, GetExtraPartList
// 0x00624700, AddExtraPart/FUN_005e7790 0x005e7790, InitItem 0x005e77b0, ClearData 0x005e7460 and IsPlayable
// 0x005e7a60. OBND reuses BoundVolume, whose radius is BoundVolume::radius (TESBoundObject::GetBoundSize, 0x0050ebf0).

// What an HDPT record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct HdptFields
{
    std::string editorId;                    // EDID
    std::string model;                       // MODL only
    BoundVolume bounds;                      // OBND; 12 bytes
    std::string fullName;                    // FULL
    // DATA is the one-byte part flags/type field. The reference switch reads it whole into cFlags and ResetFormData
    // defaults it to 0; bit 0 is Playable (IsPlayable_005e7a60), the only bit the FNV reference names.
    std::uint8_t partFlags = 0;              // DATA, 1 byte
    // PNAM is the part type. The wire field is a 4-byte word even though FNV's values fit a byte: 0 Miscellaneous,
    // 1 Face, 2 Eyes, 3 Hair, 4 Facial Hair, 5 Scar, 6 Eyebrows. The reference Load switch does not read it, but the
    // FO3/FNV record format carries it (OpenMW's ESM4 HDPT reader reads SUB_PNAM into an unsigned 32-bit type).
    std::uint32_t partType = 0;              // PNAM, 4 bytes
    FormId textureSet = 0;                   // TNAM; FormID of a TXST record (0 when absent)
    std::vector<FormId> extraParts;          // HNAM, every FormID in record order
    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL (MODT/MODD/MOSD/MODS are model data, not paths), DATA, HNAM and MODS. The
// port additionally decodes PNAM and TNAM, the type and texture-set fields the record format carries. Unknown tags
// are ignored, as the reference switch has no default case. A fixed-size chunk shorter than its reader is an error
// rather than a default, and HNAM is repeatable, so its order is preserved.
HdptFields decode_hdpt(const std::uint8_t* payload, std::size_t size);

class BGSHeadPart final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 9;

    BGSHeadPart() noexcept { set_form_type(kFormType); }
    explicit BGSHeadPart(HdptFields fields);
    ~BGSHeadPart() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::uint8_t part_flags() const noexcept { return partFlags_; }
    bool is_playable() const noexcept { return (partFlags_ & 1u) != 0; }
    // The byte view of PNAM; FNV's type values are 0-6.
    std::uint8_t part_type() const noexcept { return static_cast<std::uint8_t>(partType_); }
    FormId texture_set() const noexcept { return textureSet_; }
    const std::vector<FormId>& extra_parts() const noexcept { return extraParts_; }
    std::size_t extra_part_count() const noexcept { return extraParts_.size(); }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    std::uint8_t partFlags_ = 0;
    std::uint32_t partType_ = 0;
    FormId textureSet_ = 0;
    std::vector<FormId> extraParts_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_hdpt_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 9 with the factory. Safe to call more than once.
void register_hdpt_form();
