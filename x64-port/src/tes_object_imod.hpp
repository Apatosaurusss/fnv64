#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/MISC

// TESObjectIMOD (form type 103).
//
// Reference shape: TESBoundObject, TESFullName, TESModelTextureSwap, TESIcon, TESScriptableForm, TESDescription,
// TESValueForm, TESWeightForm, BGSDestructibleObjectForm, BGSMessageIcon and BGSPickupPutdownSounds; the reference
// asserts 0xb0. The port keeps the values other subsystems read - model, bounds, full name, icon, script, description
// marker, the pickup/putdown sounds and the DATA value/weight pair - and lets the compiler choose the size.
//
// TESObjectIMOD::Load is 0x0051a030, the constructor 0x00519cc0, InitItem 0x00519fc0 and SaveRecord 0x0051a420.
// OBND reuses BoundVolume from tes_object_stat.hpp.
//
// The record name is a trap: IMOD is the "Item Mod" inventory record, not an image-space modifier. Its DATA is the
// 8-byte generic item block that TESForm::LoadData (0x004861f0) fills: int32 value at +0 (TESValueForm) and float
// weight at +4 (TESWeightForm), the same pair MISC carries. The duration/animation/blend block is IMAD's DATA - the
// other record (type 84, TESImageSpaceModifier, ImageSpaceModifierEffectData, 0xf4 bytes) - and is not in this payload.

// What an IMOD record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ImodFields
{
    std::string editorId;                 // EDID
    BoundVolume bounds;                   // OBND; 12-byte ShortPoint3 pair
    std::string fullName;                 // FULL
    std::string model;                    // MODL only; MODT/MODD/MOSD/MODS are model data
    std::string icon;                     // ICON; TESIcon's large icon filename
    std::string messageIcon;              // MICO; BGSMessageIcon's small icon filename
    FormId script = 0;                    // SCRI
    bool hasDescription = false;          // DESC marker; TESDescription stores a file offset, not text or a pointer
    FormId pickupSound = 0;               // YNAM
    FormId putdownSound = 0;              // ZNAM
    std::int32_t value = 0;               // DATA +0; TESValueForm
    float weight = 0.0f;                  // DATA +4; TESWeightForm
    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL/MODT/MODD/MOSD/MODS, ICON, MICO, SCRI, DESC, DEST/DSTD, YNAM, ZNAM and DATA.
// MODT/MODD/MOSD/MODS are a texture list, model flags and the swap list, not paths; DEST/DSTD are dropped until the
// destruction component exists. Unknown tags are ignored, as the reference switch has no default case. A fixed-size
// chunk shorter than its reader is an error rather than a default.
ImodFields decode_imod(const std::uint8_t* payload, std::size_t size);

class TESObjectIMOD : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 103;
    TESObjectIMOD() noexcept { set_form_type(kFormType); }
    explicit TESObjectIMOD(ImodFields fields);
    ~TESObjectIMOD() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& model() const noexcept { return model_; }
    const std::string& icon() const noexcept { return icon_; }
    const std::string& message_icon() const noexcept { return messageIcon_; }
    FormId script() const noexcept { return script_; }
    bool has_description() const noexcept { return hasDescription_; }
    FormId pickup_sound() const noexcept { return pickupSound_; }
    FormId putdown_sound() const noexcept { return putdownSound_; }
    std::int32_t value() const noexcept { return value_; }
    float weight() const noexcept { return weight_; }

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string fullName_;
    std::string model_;
    std::string icon_;
    std::string messageIcon_;
    FormId script_ = 0;
    bool hasDescription_ = false;
    FormId pickupSound_ = 0;
    FormId putdownSound_ = 0;
    std::int32_t value_ = 0;
    float weight_ = 0.0f;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_imod_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 103 with the factory. Idempotent in effect: a second call is refused by register_form_constructor.
void register_imod_form();
