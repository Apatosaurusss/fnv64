#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume (OBND parses identically for every bound object)

class FormRegistry;

// TESObjectMISC (form type 31), ported after STAT.
//
// Reference shape: TESBoundObject, TESFullName, TESModelTextureSwap, TESIcon, TESScriptableForm, TESValueForm,
// TESWeightForm, BGSDestructibleObjectForm, BGSMessageIcon, BGSPickupPutdownSounds; the reference asserts 0xac. The port
// keeps the values other subsystems read and lets the compiler choose the size. OBND is the shared 12-byte bound volume,
// so BoundVolume comes from tes_object_stat.hpp rather than a second copy.

// What a MISC record supplies. Separate from the object so a record can be decoded and checked without constructing a
// form, which is also how the bulk path counts failures.
struct MiscFields
{
    std::string editorId;                 // EDID
    std::string model;                    // MODL
    BoundVolume bounds;                   // OBND
    std::string fullName;                 // FULL
    std::int32_t value = 0;               // DATA low dword (TESValueForm)
    float weight = 0.0f;                  // DATA high dword (TESWeightForm)
    FormId loopingSound = 0;              // RNAM; InitItem (0x0051a9a0) resolves it and Save (0x0051ae80) writes it
    FormId pickupSound = 0;               // YNAM; BGSPickupPutdownSounds loads and saves it
    FormId putdownSound = 0;              // ZNAM; same component as YNAM
    std::string error;
};

struct MiscSoundResolution
{
    std::size_t missingSounds = 0;
};

// TESObjectMISC::Load (0x0051aaa0): EDID, OBND, FULL, MODL, ICON, MICO, SCRI, DEST/DSTD, YNAM, ZNAM, DATA, RNAM.
// Unknown tags are ignored, as the reference switch has no default case. Missing optional tags default; a walk that runs
// past the payload, a short OBND or a short DATA is an error.
MiscFields decode_misc(const std::uint8_t* payload, std::size_t size);

class TESObjectMISC : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 31;
    TESObjectMISC() noexcept { set_form_type(kFormType); }
    explicit TESObjectMISC(MiscFields fields);
    ~TESObjectMISC() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::int32_t value() const noexcept { return value_; }
    float weight() const noexcept { return weight_; }
    FormId looping_sound() const noexcept { return loopingSound_; }
    FormId pickup_sound() const noexcept { return pickupSound_; }
    FormId putdown_sound() const noexcept { return putdownSound_; }
    // Sound-only portion of InitItem; resolve after record FormIDs are mapped to the active load order.
    MiscSoundResolution resolve_sound_references(const FormRegistry& registry);

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    std::int32_t value_ = 0;
    float weight_ = 0.0f;
    FormId loopingSound_ = 0;
    FormId pickupSound_ = 0;
    FormId putdownSound_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_misc_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 31 with the factory. Idempotent in effect: a second call is refused by register_form_constructor.
void register_misc_form();
