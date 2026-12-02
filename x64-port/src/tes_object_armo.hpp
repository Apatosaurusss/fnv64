#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume (OBND parses identically for every bound object)

// TESObjectARMO (form type 24).
//
// Reference shape: TESBoundObject, TESFullName, TESScriptableForm, TESEnchantableForm, TESValueForm, TESWeightForm,
// TESHealthForm, TESBipedModelForm, BGSDestructibleObjectForm, BGSEquipType, BGSRepairItemList, BGSBipedModelList and
// BGSPickupPutdownSounds; the reference asserts 0x190. The port keeps the values other subsystems read - model, bound
// volume, full name, script, enchantment link and amount, biped slot mask and general flags, value, health, weight, the
// armour data block, the equip type and the FormID links - and lets the compiler choose the size.
//
// TESObjectARMO::Load is 0x00512fd0, the constructor 0x005129f0, the destructor 0x00512bd0, ResetFormData
// (InitializeData) 0x00512e10, InitItem 0x00512e60 and Save 0x00513d90. GetArmorRating (0x004be060) returns
// m_usArmorRating / 100, GetDamageThreshold (0x004be180) returns fArmorProtectionValue, and GetModulatesVoice
// (0x004bfd80) tests bit 0 of ArmorData::cFlags. ArmorData itself is 12 bytes: uint16 rating at +0, two pad bytes,
// float protection at +4, flag byte at +8, subtype byte at +9, two pad bytes.

// What an ARMO record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ArmoFields
{
    std::string editorId;                        // EDID
    std::string model;                           // MODL only; MOD2/MOD3/MOD4 are the other sex/ground models
    BoundVolume bounds;                          // OBND
    std::string fullName;                        // FULL
    FormId script = 0;                           // SCRI; TESScriptableForm
    FormId enchantment = 0;                      // EITM/ENAM; TESEnchantableForm::m_pFormEnchanting
    std::uint16_t enchantmentAmount = 0;         // EAMT/ANAM; TESEnchantableForm::m_usFormEnchantmentAmount

    // BMDT. The reference branches on TESFile::GetFormVersion(): below 11 it reads the 4-byte
    // TESObjectARMOOldBipedModel {uint16 slots; uint8 flags; one alignment byte}; otherwise it reads the 8-byte
    // BipedModelForm {uint32 slots; uint8 flags; three pad bytes}. decode_armo has no record version, so the chunk
    // length selects the same layouts (>= 8 current, >= 4 old, anything shorter is malformed). Both paths clear 0x10
    // from the general flags.
    std::uint32_t partMask = 0;                  // biped slot mask
    std::uint8_t bipedFlags = 0;                 // general flags, 0x10 cleared on load

    // DATA. Current FNV records store 12 bytes: int32 value at +0, uint32 max condition at +4, float weight at +8.
    // The reference also accepts the 14-byte legacy block (GetDataSizeAdjustment() == 12, so chunkSize - 12 == 2) and
    // copies its first word into ArmorData::m_usArmorRating; that block is the older layout with uint16 rating at +0,
    // int32 value at +2, uint32 health at +6 and float weight at +10.
    std::int32_t value = 0;                      // TESValueForm
    std::uint32_t health = 0;                    // TESHealthForm
    float weight = 0.0f;                         // TESWeightForm

    // DNAM. FNV stores the 12-byte ArmorData block: uint16 rating at +0, uint16 unused at +2, float protection
    // (damage threshold) at +4, uint8 flags at +8 (bit 0 = Modulates Voice), uint8 subtype at +9, two pad bytes.
    // The reference reads sizeof(ArmorData) through GetChunkData, which zero-fills a short chunk; this port treats a
    // truncated fixed-width block as malformed, like OBND and DATA.
    std::uint16_t armorRating = 0;               // ArmorData::m_usArmorRating, game value is this / 100
    float damageThreshold = 0.0f;                // ArmorData::fArmorProtectionValue
    std::uint8_t armorFlags = 0;                 // ArmorData::cFlags; bit 0 = Modulates Voice
    std::uint8_t armorSubtype = 0;               // ArmorData::m_ucSubtype

    // BIPL is the armour add-on list link: one FormID pointing at a FLST whose entries are ARMA add-on forms. The
    // reference has a single BGSBipedModelList pointer and SetBipedModelList overwrites it, so a repeated BIPL keeps
    // the last value; the vector preserves record order for callers that want to see it.
    std::vector<FormId> addOns;                  // BIPL, in record order (retail records carry one)
    FormId repairList = 0;                       // REPL; BGSRepairItemList::pListForm (FLST of repair items)

    // ETYP. FNV ARMO has no KWDA/KSIZ keyword list; the equip-type component is the keyword-like link here.
    // BGSEquipType's constructor default is ET_NONE (-1).
    std::int32_t equipType = -1;                 // ETYP

    std::string error;
};

// Load's switch: EDID, OBND, FULL, SCRI, EITM/ENAM, EAMT/ANAM, BMDT, MODL (MODT/MODD/MOSD/MODS/BMCT are model data),
// DATA, DNAM, BIPL, REPL and ETYP. DEST/DSTD, ICON/MICO and the pickup/putdown sounds are skipped until their
// consumers exist. Unknown tags are ignored, as the reference has no default case. A fixed-size chunk shorter than
// its reader is an error rather than a default.
ArmoFields decode_armo(const std::uint8_t* payload, std::size_t size);

class TESObjectARMO : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 24;
    TESObjectARMO() noexcept { set_form_type(kFormType); }
    explicit TESObjectARMO(ArmoFields fields);
    ~TESObjectARMO() override = default;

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
    std::uint32_t health() const noexcept { return health_; }
    float weight() const noexcept { return weight_; }
    std::uint16_t armor_rating() const noexcept { return armorRating_; }
    float damage_threshold() const noexcept { return damageThreshold_; }
    std::uint8_t armor_flags() const noexcept { return armorFlags_; }
    std::uint8_t armor_subtype() const noexcept { return armorSubtype_; }
    const std::vector<FormId>& add_ons() const noexcept { return addOns_; }
    // The reference's single BGSBipedModelList pointer: the last BIPL chunk wins.
    FormId biped_model_list() const noexcept { return addOns_.empty() ? 0 : addOns_.back(); }
    FormId repair_list() const noexcept { return repairList_; }
    std::int32_t equip_type() const noexcept { return equipType_; }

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
    std::uint32_t health_ = 0;
    float weight_ = 0.0f;
    std::uint16_t armorRating_ = 0;
    float damageThreshold_ = 0.0f;
    std::uint8_t armorFlags_ = 0;
    std::uint8_t armorSubtype_ = 0;
    std::vector<FormId> addOns_;
    FormId repairList_ = 0;
    std::int32_t equipType_ = -1;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_armo_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 24 with the factory. Safe to call more than once; a repeat is refused by register_form_constructor.
void register_armo_form();
