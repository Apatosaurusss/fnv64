#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESHair (HAIR, form type 10).
//
// Reference shape: TESForm, TESFullName, TESModel and TESTexture, then one flag byte; the reference asserts 0x4c, with
// cFlags at +0x48. The port keeps the values a plugin record supplies - editor ID, full name, model path, texture path
// and the flag byte - and lets the compiler choose the size.
//
// TESHair::TESHair is 0x005fdaa0, Load 0x005fdcb0 (TESForm vtable slot 8 / LoadForm), ResetFormData 0x005fdc30,
// Save 0x005fdc50, the scalar deleting destructor 0x005fdb60, Copy 0x005fde80 and Compare 0x005fded0. The flag
// accessors are TESHair_GetPlayable 0x005fdf40, TESHair_CanBeMale 0x005fdf60, IsFlag4Clear 0x005fdf80 and
// IsHairValidForNPC/CanBeHairForNPC 0x005fdfa0.

// What a HAIR record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct HairFields
{
    std::string editorId;                // EDID
    std::string fullName;                // FULL
    std::string model;                   // MODL only
    std::string icon;                    // ICON; the hair texture path (TESTexture::FullNameComponent)
    // DATA is the one-byte hair flags field. Load reads it whole into cFlags and ResetFormData defaults it to 0. The
    // bits, as GECK's GetHairFlags and the reference accessors define them:
    //   0x01 playable      (TESHair_GetPlayable, 0x005fdf40)
    //   0x02 not male      (TESHair_CanBeMale returns false when set, 0x005fdf60)
    //   0x04 not female    (IsFlag4Clear returns false when set, 0x005fdf80)
    //   0x08 fixed colour  (hair colour selection is ignored; TES4/Oblivion HAIR flag bit 3)
    std::uint8_t flags = 0;              // DATA, 1 byte
    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL/MODT, ICON and DATA. Unknown tags are ignored, as the reference switch has no
// default case. A fixed-size chunk shorter than its reader is an error rather than a default. OBND is validated at its
// 12-byte wire size but not stored: TESForm::readOBNDSubRecord handles it generically and the reference TESHair has no
// bound-data member. MODT is model texture data, not a path, so only MODL replaces the model string.
HairFields decode_hair(const std::uint8_t* payload, std::size_t size);

class TESHair final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 10;

    TESHair() noexcept { set_form_type(kFormType); }
    explicit TESHair(HairFields fields);
    ~TESHair() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& model() const noexcept { return model_; }
    // The ICON texture path; named icon to match TESEyes and the shared TESTexture component.
    const std::string& icon() const noexcept { return icon_; }
    std::uint8_t flags() const noexcept { return flags_; }
    bool is_playable() const noexcept { return (flags_ & 1u) != 0; }
    bool is_male_allowed() const noexcept { return (flags_ & 2u) == 0; }
    bool is_female_allowed() const noexcept { return (flags_ & 4u) == 0; }
    bool is_fixed_color() const noexcept { return (flags_ & 8u) != 0; }

private:
    std::string editorId_;
    std::string fullName_;
    std::string model_;
    std::string icon_;
    std::uint8_t flags_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_hair_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 10 with the factory. Safe to call more than once.
void register_hair_form();
