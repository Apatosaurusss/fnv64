#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI

class FormRegistry;

// BGSTalkingActivator (record TACT, form type 22).
//
// Reference shape: TESObjectACTI plus pTempRef (+0x90) and pVoiceType (+0x94); the reference asserts 0x98. The port keeps
// the record values as a data class - model, bound volume, full name, script, the looping sound, the radio template and
// the voice type - and lets the compiler choose the size.
//
// BGSTalkingActivator::BGSTalkingActivator is 0x004fe640, Load 0x004fe890, InitItem 0x004fe7c0, ResetFormData
// 0x004fe7a0, Save 0x004fec10, Copy 0x004fecf0, Compare 0x004fed50, IsRadioStation 0x004fede0, LoadGame 0x004ff850,
// SaveGame 0x004ff800, InitLoadGame 0x004ff8a0 and Revert 0x004ff930. The three sub-record setters are
// SetLoopingSound 0x004febb0 (SNAM, +0x74), SetRadioTemplate 0x004febd0 (INAM, +0x7c) and SetVoiceType 0x004febf0
// (VNAM, +0x94).
//
// Load's switch is the ACTI switch without WNAM, RNAM and XATO. SNAM is still the looping sound (the sound the
// activator talks through), INAM the radio template, and VNAM is repurposed as the voice type - the field this type adds
// over ACTI. DEST/DSTD are dropped with the destruction component and the model-data tags are not paths.

// What a TACT record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct TalkingActivatorFields
{
    std::string editorId;              // EDID
    std::string model;                 // MODL
    BoundVolume bounds;                // OBND
    std::string fullName;              // FULL
    FormId script = 0;                 // SCRI; TESScriptableForm::m_pFormScript
    FormId loopingSound = 0;           // SNAM; m_pSoundEffect (+0x74), the talking sound
    FormId radioTemplate = 0;          // INAM; pRadioTemplate (+0x7c)
    FormId voiceType = 0;              // VNAM; pVoiceType (+0x94), BGSTalkingActivator's own field
    std::string error;
};

// Load's switch (0x004fe890): EDID, OBND, FULL, MODL (MODT/MODD/MOSD/MODS are model data, not paths), SCRI,
// DEST/DSTD (dropped until the destruction component exists), SNAM, INAM and VNAM. Unknown tags are ignored, as the
// reference has no default case; that includes ACTI's WNAM, RNAM and XATO. Load reads the fixed-size tags through
// GetChunkData into a zeroed word, so a chunk shorter than four bytes zero-fills its tail. OBND under 12 bytes cannot
// supply the bound volume and is malformed. Broken sub-record framing is reported by the shared walk.
TalkingActivatorFields decode_talking_activator(const std::uint8_t* payload, std::size_t size);

class BGSTalkingActivator : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 22;
    BGSTalkingActivator() noexcept { set_form_type(kFormType); }
    explicit BGSTalkingActivator(TalkingActivatorFields fields);
    ~BGSTalkingActivator() override = default;

    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId script() const noexcept { return script_; }
    FormId looping_sound() const noexcept { return loopingSound_; }
    FormId radio_template() const noexcept { return radioTemplate_; }
    FormId voice_type() const noexcept { return voiceType_; }
    // Voice-type lookup fragment of InitItem; inherited ACTI and model-component work remains separate.
    bool resolve_voice_type_reference(const FormRegistry& registry);

private:
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    FormId script_ = 0;
    FormId loopingSound_ = 0;
    FormId radioTemplate_ = 0;
    FormId voiceType_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_talking_activator_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 22 with the factory. Safe to call more than once.
void register_talking_activator_form();
