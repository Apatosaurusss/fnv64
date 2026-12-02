#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT

class FormRegistry;

// TESFlora (form type 38, record FLOR).
//
// Reference shape: TESProduceForm + TESObjectACTI (harvest data over the activator fields); the reference asserts 0x9c,
// which is ACTI's 0x90 plus TESProduceForm's 0xc. The port keeps the values the record supplies - model path, bound
// volume, full name, script and the produce component - and lets the compiler choose the size.
//
// TESFlora::Load is 0x00508610, Save 0x00508920, InitItem 0x005085b0, Copy 0x00508990 and Compare 0x005089d0.
// OBND reuses BoundVolume (TESBoundObject::LoadBoundData, 0x0050e810, reads 12 bytes).

// What a FLOR record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct FlorFields
{
    std::string editorId;                                   // EDID
    BoundVolume bounds;                                     // OBND
    std::string fullName;                                   // FULL
    std::string model;                                      // MODL only
    FormId script = 0;                                      // SCRI; TESScriptableForm::m_pFormScript
    FormId ingredient = 0;                                  // PFIG; TESProduceForm::pFormIngredient
    std::array<std::uint8_t, 4> produceChance = {0, 0, 0, 0}; // PFPC; TESProduceForm::iProduceChance[4]
    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL (MODT/MODD/MOSD/MODS are model data, not paths), SCRI, PFIG, PFPC and
// DEST/DSTD (dropped until the destruction component exists). Unknown tags are ignored, as the reference has no default
// case. A fixed-size chunk shorter than its reader is an error rather than a default.
FlorFields decode_flor(const std::uint8_t* payload, std::size_t size);

struct FlorReferenceResolution
{
    bool missingScript = false;
    bool missingIngredient = false;
};

class TESObjectFLOR : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 38;
    TESObjectFLOR() noexcept { set_form_type(kFormType); }
    explicit TESObjectFLOR(FlorFields fields);
    ~TESObjectFLOR() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& model() const noexcept { return model_; }
    FormId script() const noexcept { return script_; }
    FormId ingredient() const noexcept { return ingredient_; }
    const std::array<std::uint8_t, 4>& production_chances() const noexcept { return produceChance_; }
    // Script and produce-component portions of InitItem; ACTI/model/destructible component work remains separate.
    FlorReferenceResolution resolve_script_and_ingredient(const FormRegistry& registry);

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string fullName_;
    std::string model_;
    FormId script_ = 0;
    FormId ingredient_ = 0;
    std::array<std::uint8_t, 4> produceChance_ = {0, 0, 0, 0};
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_flor_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 38 with the factory. Safe to call more than once.
void register_flor_form();
