#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI

class FormRegistry;

// TESIdleForm (IDLE, form type 72).
//
// Reference shape: TESForm + TESModelAnim (TESModel), PerkEntryConditionSet, IdleAnimationData and the two idle links;
// the reference asserts 0x54. The port keeps the values other subsystems read - the editor ID, the animation file, the
// bound volume, the 8-byte state block and the idle links - and lets the compiler choose the size.
//
// TESIdleForm::LoadForm is 0x005fe810, ResetFormData 0x005fe3b0 and InitItem 0x005feb90. LoadForm's switch handles EDID,
// OBND, MODL/MODT, DATA, CTDA and ANAM. There is no separate animation-event-name subrecord: EDID names the idle and is
// the animation-event name scripts use (PlayIdle), while MODL is the .kf animation file that CheckIdleFile (0x005ff280)
// tests for the extension.
//
// DATA is exactly eight bytes (ReadTypedData(&data, 8)) and ANAM is two 32-bit FormIDs at once. A chunk shorter than its
// reader is malformed rather than a default.

// IdleAnimationData, read whole from DATA and byte-swapped by 0x005fea20 (the uint16 at +0x04).
struct IdleAnimationData
{
    std::uint8_t animationGroupSection = 7;   // +0x00; ResetFormData defaults it to 7 (Special Idle)
    std::uint8_t loopingMin = 0;              // +0x01
    std::uint8_t loopingMax = 0;              // +0x02
    std::uint8_t unknown03 = 0;               // +0x03
    std::uint16_t replayDelay = 0;            // +0x04; ResetFormData clears it
    std::uint8_t idleFlags = 0;               // +0x06
    std::uint8_t unknown07 = 0;               // +0x07
};

// What an IDLE record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct IdleFields
{
    std::string editorId;                 // EDID
    BoundVolume bounds;                   // OBND
    std::string model;                    // MODL; the .kf animation file path
    IdleAnimationData data;               // DATA
    FormId parentIdle = 0;                // ANAM first dword; TESIdleForm::pParentIdle
    FormId previousIdle = 0;              // ANAM second dword; TESIdleForm::pPrevIdle
    std::string error;
};

// LoadForm's switch: EDID, OBND, MODL (MODT/MODD/MOSD/MODS are model data, not paths), DATA, CTDA and ANAM. CTDA belongs
// to PerkEntryConditionSet and is skipped until the conditions component is ported. Unknown tags are ignored, as the
// reference has no default case.
IdleFields decode_idle(const std::uint8_t* payload, std::size_t size);

struct IdleReferenceResolution
{
    bool missingParent = false;
    bool missingPrevious = false;
    bool resetAnimationGroup = false;
};

class TESIdleForm : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 72;
    TESIdleForm() noexcept { set_form_type(kFormType); }
    explicit TESIdleForm(IdleFields fields);
    ~TESIdleForm() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& model() const noexcept { return model_; }
    const IdleAnimationData& idle_data() const noexcept { return data_; }
    std::uint8_t animation_group_section() const noexcept { return data_.animationGroupSection; }
    std::uint8_t looping_min() const noexcept { return data_.loopingMin; }
    std::uint8_t looping_max() const noexcept { return data_.loopingMax; }
    std::uint16_t replay_delay() const noexcept { return data_.replayDelay; }
    std::uint8_t idle_flags() const noexcept { return data_.idleFlags; }
    FormId parent_idle() const noexcept { return parentIdle_; }
    FormId previous_idle() const noexcept { return previousIdle_; }
    // FormID and animation-group fragment of InitItem; CTDA condition initialization remains separate.
    IdleReferenceResolution resolve_references(const FormRegistry& registry);

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string model_;
    IdleAnimationData data_;
    FormId parentIdle_ = 0;
    FormId previousIdle_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_idle_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 72 with the factory. Safe to call more than once.
void register_idle_form();
