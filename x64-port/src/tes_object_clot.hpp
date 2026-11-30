#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume (OBND parses identically for every bound object)

// TESObjectCLOT (form type 26).
//
// Reference shape: TESBoundObject, TESFullName, TESScriptableForm, TESEnchantableForm, TESValueForm, TESWeightForm,
// TESBipedModelForm, BGSDestructibleObjectForm and BGSEquipType; the reference asserts 0x154. The port keeps the values
// other subsystems read - model, bound volume, full name, script, the enchantment link and amount, the biped slot mask
// and general flags, value and weight - and lets the compiler choose the size.
//
// TESObjectCLOT::Load is 0x00515760, Save 0x00515f40, InitItem 0x005156d0 and InitializeData 0x005156b0. OBND reuses
// BoundVolume (TESBoundObject::LoadBoundData, 0x0050e810). Clothing has no TESHealthForm or ArmorData: an armour rating
// belongs to TESObjectARMO (type 24), not to this record.
//
// Flags come from BMDT, not DATA. BMDT is TESBipedModelForm's slots+general flags; DATA carries TESValueForm's int32 and
// TESWeightForm's float, which is the only thing the two components supply for a clothing record.

// What a CLOT record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ClotFields
{
    std::string editorId;                 // EDID
    std::string model;                    // MODL only; MODT/MODD/MOSD/MODS are model data, not paths
    BoundVolume bounds;                   // OBND
    std::string fullName;                 // FULL
    FormId script = 0;                    // SCRI; TESScriptableForm
    FormId enchantment = 0;               // EITM/ENAM; TESEnchantableForm
    std::uint16_t enchantmentAmount = 0;  // EAMT/ANAM
    std::uint32_t partMask = 0;           // BMDT biped slot mask; unsigned long in TESBipedModelForm
    std::uint8_t bipedFlags = 0;          // BMDT general flags; Load clears bit 0x10
    std::int32_t value = 0;               // DATA first dword (TESValueForm)
    float weight = 0.0f;                  // DATA second dword (TESWeightForm)
    std::string error;
};

// Load's switch: EDID, OBND, FULL, SCRI, EITM/ENAM, EAMT/ANAM, BMDT, MODL (MODT/MODD/MOSD/MODS are model data), the
// model extras, ICON/MICO, DEST/DSTD and ETYP are skipped until their consumers exist, and DATA. Unknown tags are
// ignored, as the reference has no default case. A fixed-size chunk shorter than its reader is an error, not a default.
ClotFields decode_clot(const std::uint8_t* payload, std::size_t size);

class TESObjectCLOT : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 26;
    TESObjectCLOT() noexcept { set_form_type(kFormType); }
    explicit TESObjectCLOT(ClotFields fields);
    ~TESObjectCLOT() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId script() const noexcept { return script_; }
    FormId enchantment() const noexcept { return enchantment_; }
    std::uint16_t enchantment_amount() const noexcept { return enchantmentAmount_; }
    std::uint32_t part_mask() const noexcept { return partMask_; }
    std::uint8_t biped_flags() const noexcept { return bipedFlags_; }
    std::int32_t value() const noexcept { return value_; }
    float weight() const noexcept { return weight_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    FormId script_ = 0;
    FormId enchantment_ = 0;
    std::uint16_t enchantmentAmount_ = 0;
    std::uint32_t partMask_ = 0;
    std::uint8_t bipedFlags_ = 0;
    std::int32_t value_ = 0;
    float weight_ = 0.0f;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_clot_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 26 with the factory. Safe to call more than once; a repeat is refused by register_form_constructor.
void register_clot_form();
