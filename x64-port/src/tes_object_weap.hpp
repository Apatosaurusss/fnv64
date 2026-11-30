#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"        // BoundVolume (OBND parses identically for every bound object)
#include "tes_object_weap_data.hpp"   // WeaponDnam / WeaponCriticalBlock / WeaponVatsBlock and their decoders

// TESObjectWEAP (WEAP, form type 40).
//
// Reference shape: TESBoundObject, TESFullName, TESModelTextureSwap, TESIcon, TESScriptableForm, TESEnchantableForm,
// TESValueForm, TESWeightForm, TESHealthForm, TESAttackDamageForm, BGSAmmoForm, BGSClipRoundsForm,
// BGSDestructibleObjectForm, BGSRepairItemList, BGSEquipType, BGSPreloadable, BGSMessageIcon, BGSBipedModelList and
// BGSPickupPutdownSounds; the reference asserts 0x388. The port keeps the values other subsystems read - model, bound
// volume, full name, script, the weapon DATA block, the three weapon sub-blocks, the ammo/scope/sound links and the
// weapon-mod links - and lets the compiler choose the size.
//
// TESObjectWEAP::LoadForm is 0x0051f630, the constructor 0x0051d770, ResetFormData (InitializeData) 0x0051ddf0,
// ClearData 0x0051e300 and InitItem 0x0051e420. The DATA chunk is handed to TESForm::LoadData (0x004861f0), which
// reads each component only while its cursor is still inside the chunk. For a weapon those components are
// TESValueForm, TESHealthForm, TESWeightForm, TESAttackDamageForm and BGSClipRoundsForm, so the current block is
// exactly 15 bytes (0x0f): int32 value at +0, uint32 health at +4, float weight at +8, uint16 damage at +12 and uint8
// clip rounds at +14. A longer block is accepted and the tail is ignored; a shorter one cannot supply every field.

// What a WEAP record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct WeapFields
{
    std::string editorId;                    // EDID
    std::string model;                       // MODL only; MOD2/MOD3/MOD4 are the shell/scope/world models
    BoundVolume bounds;                      // OBND
    std::string fullName;                    // FULL
    FormId script = 0;                       // SCRI; TESScriptableForm

    // DATA, the 15-byte TESForm::LoadData block (see above).
    std::int32_t value = 0;                  // +0, TESValueForm
    std::uint32_t health = 0;                // +4, TESHealthForm
    float weight = 0.0f;                     // +8, TESWeightForm
    std::uint16_t damage = 0;                // +12, TESAttackDamageForm
    std::uint8_t clipRounds = 0;             // +14, BGSClipRoundsForm

    // DNAM is WeaponProperties' 0xcc-byte wire block. The shared decoder also applies the reference's
    // ResetFormData/version-migration defaults and clears an invalid weapon type, so a record without DNAM still starts
    // from the same defaults (0.1/0.5 fire delays, grip 255, limb multiplier 1.0, weapon skill 45, resistance -1).
    WeaponDnam dnam;                         // DNAM
    WeaponCriticalBlock critical;            // CRDT, 16 bytes
    WeaponVatsBlock vats;                    // VATS, 20 bytes

    FormId ammo = 0;                         // NAM0; BGSAmmoForm
    FormId scopeEffect = 0;                  // EFSD; TESEffectShader shown through the scope
    FormId impactDataSet = 0;                // INAM; BGSImpactDataSet

    // BGSPickupPutdownSounds and the weapon sound slots. SNAM's first chunk fills the attack slot and a second one the
    // distant slot, because Load probes GetAttackSound(false) before choosing the setter.
    FormId pickupSound = 0;                  // YNAM
    FormId putdownSound = 0;                 // ZNAM
    FormId attackSound = 0;                  // SNAM
    FormId distantAttackSound = 0;           // second SNAM
    FormId attackSound2 = 0;                 // XNAM
    FormId attackLoopSound = 0;              // NAM7
    FormId attackFailSound = 0;              // TNAM
    FormId meleeBlockSound = 0;              // NAM6
    FormId idleSound = 0;                    // UNAM
    FormId equipSound = 0;                   // NAM9
    FormId unequipSound = 0;                 // NAM8
    FormId modAttackSound = 0;               // WMS1 while WMS2 is still empty
    FormId modAttackSound2 = 0;              // WMS1 after WMS2 (Load probes GetModDistantAttackSound())
    FormId modDistantAttackSound = 0;        // WMS2

    // WMI1/WMI2/WMI3: the weapon-mod item links (TESObjectIMOD). The reference has three pointer slots and overwrites
    // them in place, so order matters; the vector keeps record order.
    std::vector<FormId> mods;

    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL (the other model paths are skipped), SCRI, NAM0, DATA, DNAM, CRDT, VATS,
// EFSD, INAM, YNAM/ZNAM, SNAM, XNAM, NAM7/TNAM/NAM6/UNAM/NAM9/NAM8, WMS1/WMS2 and WMI1/WMI2/WMI3. MODD/MOSD/MODT/MODS,
// MOD2/MOD3/MOD4, ICON/MICO, EITM/ENAM, EAMT/ANAM, DEST/DSTD, REPL, ETYP, BIPL, WNAM/WNM1-WNM7, MWD1-MWD7/MWT1-MWT7,
// NNAM, VANM and VNAM stay with their components; unknown tags are ignored because the reference switch has no default
// case. A fixed-size chunk shorter than its reader is an error rather than a default.
//
// The port's plugin index carries no record form version, as for the other ported records. FNV retail records are
// version 15, and the shared DNAM helper's only version boundary that matters here is "<14"; 15 selects the current
// block copy and sanitization.
WeapFields decode_weap(const std::uint8_t* payload, std::size_t size);

class TESObjectWEAP final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 40;
    TESObjectWEAP() noexcept { set_form_type(kFormType); }
    explicit TESObjectWEAP(WeapFields fields);
    ~TESObjectWEAP() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId script() const noexcept { return script_; }
    std::int32_t value() const noexcept { return value_; }
    std::uint32_t health() const noexcept { return health_; }
    float weight() const noexcept { return weight_; }
    std::uint16_t damage() const noexcept { return damage_; }
    std::uint8_t clip_rounds() const noexcept { return clipRounds_; }
    const WeaponDnam& dnam() const noexcept { return dnam_; }
    const WeaponCriticalBlock& critical() const noexcept { return critical_; }
    const WeaponVatsBlock& vats() const noexcept { return vats_; }
    FormId ammo() const noexcept { return ammo_; }
    FormId scope_effect() const noexcept { return scopeEffect_; }
    FormId impact_data_set() const noexcept { return impactDataSet_; }
    FormId pickup_sound() const noexcept { return pickupSound_; }
    FormId putdown_sound() const noexcept { return putdownSound_; }
    FormId attack_sound() const noexcept { return attackSound_; }
    FormId distant_attack_sound() const noexcept { return distantAttackSound_; }
    FormId attack_sound2() const noexcept { return attackSound2_; }
    FormId attack_loop_sound() const noexcept { return attackLoopSound_; }
    FormId attack_fail_sound() const noexcept { return attackFailSound_; }
    FormId melee_block_sound() const noexcept { return meleeBlockSound_; }
    FormId idle_sound() const noexcept { return idleSound_; }
    FormId equip_sound() const noexcept { return equipSound_; }
    FormId unequip_sound() const noexcept { return unequipSound_; }
    FormId mod_attack_sound() const noexcept { return modAttackSound_; }
    FormId mod_attack_sound2() const noexcept { return modAttackSound2_; }
    FormId mod_distant_attack_sound() const noexcept { return modDistantAttackSound_; }
    const std::vector<FormId>& mods() const noexcept { return mods_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    FormId script_ = 0;
    std::int32_t value_ = 0;
    std::uint32_t health_ = 0;
    float weight_ = 0.0f;
    std::uint16_t damage_ = 0;
    std::uint8_t clipRounds_ = 0;
    WeaponDnam dnam_;
    WeaponCriticalBlock critical_;
    WeaponVatsBlock vats_;
    FormId ammo_ = 0;
    FormId scopeEffect_ = 0;
    FormId impactDataSet_ = 0;
    FormId pickupSound_ = 0;
    FormId putdownSound_ = 0;
    FormId attackSound_ = 0;
    FormId distantAttackSound_ = 0;
    FormId attackSound2_ = 0;
    FormId attackLoopSound_ = 0;
    FormId attackFailSound_ = 0;
    FormId meleeBlockSound_ = 0;
    FormId idleSound_ = 0;
    FormId equipSound_ = 0;
    FormId unequipSound_ = 0;
    FormId modAttackSound_ = 0;
    FormId modAttackSound2_ = 0;
    FormId modDistantAttackSound_ = 0;
    std::vector<FormId> mods_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_weap_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 40 with the factory. Safe to call more than once; a repeat is refused by register_form_constructor.
void register_weap_form();
