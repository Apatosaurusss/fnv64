#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume (OBND parses identically for every bound object)

// TESObjectARMA (form type 96, record signature 'ARMA'), the armour addon.
//
// Reference shape: TESObjectARMA derives from TESObjectARMO and adds no members; both assert 0x190. The reference
// therefore loads the ARMO component set (TESBipedModelForm's slots, male/female biped and world models, BGSEquipType,
// TESValueForm/TESWeightForm's DATA, ArmorData's DNAM). The port is a standalone data class on FormBase, like the
// ARMO/CLOT ports, and keeps the values other subsystems read.
//
// TESObjectARMA::Load is 0x005120a0, the constructor 0x00511e40, the destructor 0x00511f30, ResetFormData
// (InitializeData) 0x00512010, InitItem 0x00512030 and Save 0x00512840. InitItem warns when partMask is zero, then
// initialises the destructible and biped components. Load ends by calling SetFormType(ENUM_FORM_ID_ARMO_ID), a
// decompiler artefact of the shared ARMO component code; the constructor sets ARMA, and the port keeps 96.
//
// FNV record shape: EDID, OBND, FULL, BMDT, the male pair MODL (biped) / MOD2 (world), the female pair MOD3 (biped) /
// MOD4 (world), ETYP, DATA and DNAM. MODT/MO2T/MO3T/MO4T, MODS/MO2S/MO3S/MO4S and MODD/MOSD are model data, texture
// and alternate-texture chunks rather than paths and are skipped until their consumers exist. RNAM and BOD2 are not
// written by FNV's loader; they are accepted because later ARMA records (and the record's original FO3 lineage) carry
// them, and because the data class is also the natural home for the race link and the body template. MOD5/MOD6 are the
// later games' first-person model slots; FNV leaves them empty.

// What an ARMA record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ArmaFields
{
    std::string editorId;                  // EDID
    std::string fullName;                  // FULL
    std::string maleModel;                 // MODL; bipedModel[0]
    std::string maleWorldModel;            // MOD2; groundModel[0]
    std::string femaleModel;               // MOD3; bipedModel[1]
    std::string femaleWorldModel;          // MOD4; groundModel[1]
    std::string firstPersonModel;          // MOD5; later-game 1st-person slot, empty for FNV
    std::string femaleFirstPersonModel;    // MOD6; later-game female 1st-person slot

    BoundVolume bounds;                    // OBND
    FormId race = 0;                       // RNAM; TESRace
    FormId addOn = 0;                      // BIPL; FLST of add-ons (ARMA is itself an add-on, so retail is empty)

    // BMDT. The reference branches on TESFile::GetFormVersion(): below 11 it reads the 4-byte old
    // {uint16 slots; uint8 flags; one alignment byte}; otherwise the 8-byte BipedModelForm {uint32 slots; uint8 flags;
    // three pad bytes}. decode_arma has no record version, so the chunk length selects the same layouts. Both branches
    // clear 0x10 from the general flags.
    std::uint32_t partMask = 0;            // biped slot mask
    std::uint8_t bipedFlags = 0;           // general/body-part flags, 0x10 cleared on load
    std::uint32_t bodyPartFlags = 0;       // BOD2 first-person flags when present, otherwise the BMDT general flags

    // DNAM. FNV writes a 12-byte block that xEdit describes as int16 DR, uint16 flags, float DT and 4 unused bytes;
    // the reference copies the same 12 bytes into ArmorData. Later ARMA records reuse the width for two priority bytes,
    // the weight-slider bytes, a detection sound value and a float weapon adjustment. Both views are retained so a
    // caller can read whichever one its record uses; FNV's unused tail and the FO4 view overlap by design.
    std::int16_t damageResistance = 0;     // DNAM +0 (FNV DR)
    std::uint16_t dataFlags = 0;           // DNAM +2 (FNV flags, bit 0 = Modulates Voice)
    float damageThreshold = 0.0f;          // DNAM +4 (FNV DT)
    std::uint8_t malePriority = 0;         // DNAM +0 (later ARMA priority view)
    std::uint8_t femalePriority = 0;       // DNAM +1
    std::uint8_t detectionSoundValue = 0;  // DNAM +6
    float weaponAdjust = 0.0f;             // DNAM +8

    // DATA. int32 value at +0, uint32 max condition at +4, float weight at +8 (TESValueForm/TESWeightForm).
    std::int32_t value = 0;
    std::uint32_t maxCondition = 0;
    float weight = 0.0f;

    // ETYP. BGSEquipType is the keyword-like link here; ET_NONE (-1) is the component default. The reference's
    // ARMA Load reads a dword into a zero-initialised local, so a missing chunk stays 0 there; the port keeps the
    // component default, matching the ARMO port.
    std::int32_t equipType = -1;

    std::string error;
};

// Load's switch: EDID, OBND, FULL, BMDT, MODL/MOD2/MOD3/MOD4, ETYP, DATA and DNAM; RNAM/BIPL/BOD2/MOD5/MOD6 are the
// cross-version extras documented above. The texture/model-data chunks and DEST/DSTD, the icons and the pickup/putdown
// sounds are skipped until their consumers exist. Unknown tags are ignored, as the reference has no default case. A
// fixed-size chunk shorter than its reader is an error rather than a default.
ArmaFields decode_arma(const std::uint8_t* payload, std::size_t size);

class TESObjectARMA : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 96;

    TESObjectARMA() noexcept { set_form_type(kFormType); }
    explicit TESObjectARMA(ArmaFields fields);
    ~TESObjectARMA() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }

    // The four FNV model slots, in record order.
    const std::string& model() const noexcept { return maleModel_; }
    const std::string& male_model() const noexcept { return maleModel_; }
    const std::string& male_world_model() const noexcept { return maleWorldModel_; }
    const std::string& female_model() const noexcept { return femaleModel_; }
    const std::string& female_world_model() const noexcept { return femaleWorldModel_; }
    const std::string& first_person_model() const noexcept { return firstPersonModel_; }
    const std::string& female_first_person_model() const noexcept { return femaleFirstPersonModel_; }

    // TESBipedModelForm::GetBipedModel/GetWorldModel fall back to the male slot when the female path is empty.
    const std::string& biped_model(bool female) const noexcept
    {
        return female && !femaleModel_.empty() ? femaleModel_ : maleModel_;
    }
    const std::string& world_model(bool female) const noexcept
    {
        return female && !femaleWorldModel_.empty() ? femaleWorldModel_ : maleWorldModel_;
    }

    const BoundVolume& bounds() const noexcept { return bounds_; }
    FormId race() const noexcept { return race_; }
    FormId add_on() const noexcept { return addOn_; }

    std::uint32_t part_mask() const noexcept { return partMask_; }
    std::uint8_t biped_flags() const noexcept { return bipedFlags_; }
    std::uint32_t body_part_flags() const noexcept { return bodyPartFlags_; }

    std::int16_t damage_resistance() const noexcept { return damageResistance_; }
    std::uint16_t data_flags() const noexcept { return dataFlags_; }
    float damage_threshold() const noexcept { return damageThreshold_; }
    std::uint8_t male_priority() const noexcept { return malePriority_; }
    std::uint8_t female_priority() const noexcept { return femalePriority_; }
    std::uint8_t detection_sound_value() const noexcept { return detectionSoundValue_; }
    float weapon_adjust() const noexcept { return weaponAdjust_; }

    std::int32_t value() const noexcept { return value_; }
    std::uint32_t max_condition() const noexcept { return maxCondition_; }
    float weight() const noexcept { return weight_; }
    std::int32_t equip_type() const noexcept { return equipType_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::string maleModel_;
    std::string maleWorldModel_;
    std::string femaleModel_;
    std::string femaleWorldModel_;
    std::string firstPersonModel_;
    std::string femaleFirstPersonModel_;
    BoundVolume bounds_;
    FormId race_ = 0;
    FormId addOn_ = 0;
    std::uint32_t partMask_ = 0;
    std::uint8_t bipedFlags_ = 0;
    std::uint32_t bodyPartFlags_ = 0;
    std::int16_t damageResistance_ = 0;
    std::uint16_t dataFlags_ = 0;
    float damageThreshold_ = 0.0f;
    std::uint8_t malePriority_ = 0;
    std::uint8_t femalePriority_ = 0;
    std::uint8_t detectionSoundValue_ = 0;
    float weaponAdjust_ = 0.0f;
    std::int32_t value_ = 0;
    std::uint32_t maxCondition_ = 0;
    float weight_ = 0.0f;
    std::int32_t equipType_ = -1;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_arma_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 96 with the factory. Safe to call more than once; a repeat is refused by register_form_constructor.
void register_arma_form();
