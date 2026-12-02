#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT

class FormRegistry;

// TESObjectACTI (form type 21).
//
// Reference shape: TESBoundAnimObject, TESFullName, TESModelTextureSwap, TESScriptableForm, BGSDestructibleObjectForm,
// BGSOpenCloseForm and TESMagicTargetForm; the reference asserts 0x90. The port keeps the values other subsystems read -
// model, bound volume, full name, script, the five form-id links and the activation prompt - and lets the compiler
// choose the size.
//
// TESObjectACTI::Load is 0x00510a90, TESObjectACTI::Save 0x00510f00, InitItem 0x00510770 and ResetFormData 0x00510710.
// OBND reuses BoundVolume, whose radius is BoundVolume::radius (TESBoundObject::GetBoundSize, 0x0050ebf0).

// What an ACTI record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ActiFields
{
    std::string editorId;                        // EDID
    std::string model;                           // MODL
    BoundVolume bounds;                          // OBND
    std::string fullName;                        // FULL
    FormId script = 0;                           // SCRI; TESScriptableForm::m_pFormScript
    FormId loopingSound = 0;                     // SNAM; m_pSoundEffect
    FormId activateSound = 0;                    // VNAM; m_pLoopSound (InitItem calls it the activate sound)
    FormId radioTemplate = 0;                    // INAM; pRadioTemplate
    FormId waterForm = 0;                        // WNAM; m_pWaterForm
    FormId radioStation = 0;                     // RNAM; m_pTalkingActivator
    std::string activationPrompt;                // XATO; m_kActivationPrompt
    std::string error;
};

struct ActiReferenceResolution
{
    bool missingScript = false;
    std::size_t missingSounds = 0;
    std::size_t missingWaterForms = 0;
};

// Load's switch: EDID, OBND, FULL, MODL (MODT/MODD/MOSD/MODS are model data, not paths), SCRI, DEST/DSTD (dropped until
// the destruction component exists), SNAM, VNAM, INAM, WNAM, RNAM and XATO. Unknown tags are ignored, as the reference
// has no default case. A fixed-size chunk shorter than its reader is an error rather than a default.
ActiFields decode_acti(const std::uint8_t* payload, std::size_t size);

class TESObjectACTI : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 21;
    TESObjectACTI() noexcept { set_form_type(kFormType); }
    explicit TESObjectACTI(ActiFields fields);
    ~TESObjectACTI() override = default;

    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId script() const noexcept { return script_; }
    FormId looping_sound() const noexcept { return loopingSound_; }
    FormId activate_sound() const noexcept { return activateSound_; }
    FormId radio_template() const noexcept { return radioTemplate_; }
    FormId water_form() const noexcept { return waterForm_; }
    FormId radio_station() const noexcept { return radioStation_; }
    const std::string& activation_prompt() const noexcept { return activationPrompt_; }
    // Resolves script, sound, and water links covered by InitItem; call after FormIDs are remapped to load order.
    ActiReferenceResolution resolve_sound_and_water_references(const FormRegistry& registry);

private:
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    FormId script_ = 0;
    FormId loopingSound_ = 0;
    FormId activateSound_ = 0;
    FormId radioTemplate_ = 0;
    FormId waterForm_ = 0;
    FormId radioStation_ = 0;
    std::string activationPrompt_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_acti_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 21 with the factory. Safe to call more than once.
void register_acti_form();
