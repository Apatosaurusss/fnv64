#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

class FormRegistry;

// AlchemyItem (ALCH, form type 47). The reference class is 0xd8 bytes and is built from MagicItemObject,
// TESModelTextureSwap, TESIcon, BGSMessageIcon, TESScriptableForm, TESWeightForm, BGSEquipType,
// BGSDestructibleObjectForm and BGSPickupPutdownSounds.
//
// AlchemyItem::AlchemyItem is 0x00402820, ResetFormData 0x00402ea0, ClearData 0x00402ef0, InitItem 0x004030f0,
// LoadMagicItemChunk 0x00403280 and SaveMagicItemComponents 0x00402f10. AlchemyItemData::Endian is 0x00403720 and
// EffectItem::Load (EFIT) is 0x00404120.
//
// On disk ALCH has a four-byte float weight in DATA and the 20-byte ingestible state in ENIT. The x86 class keeps that
// state in AlchemyItemData at +0xb8: value (default -1), flags byte, withdrawal effect, addiction chance and consume
// sound. The port keeps decoded values rather than the multiple-inheritance layout.

// One entry of the Effect collection: EFID names the MGEF, EFIT carries the 20-byte in-memory MagicEffectEntry.
struct AlchEffectEntry
{
    FormId effect = 0;                 // EFID, MGEF FormID
    std::int32_t magnitude = 0;        // EFIT +0, m_iMagnitude
    std::uint32_t area = 0;            // EFIT +4, m_iArea
    std::uint32_t duration = 0;        // EFIT +8, m_iPayloadInteger
    std::uint32_t range = 0;           // EFIT +12, m_eRange (0 self, 1 touch, 2 target)
    std::int32_t actorValue = -1;      // EFIT +16, m_eAssociatedActorValue
};

// What an ALCH record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct AlchFields
{
    std::string editorId;                 // EDID
    std::string model;                    // MODL only; MODT/MODD/MOSD/MODS are model data
    BoundVolume bounds;                   // OBND
    std::string fullName;                 // FULL
    std::string icon;                     // ICON
    FormId script = 0;                    // SCRI
    FormId pickupSound = 0;               // YNAM; BGSPickupPutdownSounds
    FormId putdownSound = 0;              // ZNAM; BGSPickupPutdownSounds
    std::int32_t equipmentType = -1;      // ETYP; BGSEquipType, -1 means none
    float weight = 0.0f;                  // DATA; TESWeightForm::fWeight
    std::int32_t value = -1;              // ENIT +0; ResetFormData clears it to -1
    std::uint8_t flags = 0;               // ENIT +4; 0x01 no auto-calc, 0x02 food, 0x04 medicine
    FormId withdrawalEffect = 0;          // ENIT +8; SPEL FormID
    float addictionChance = 0.0f;         // ENIT +12
    FormId consumeSound = 0;              // ENIT +16; SOUN FormID
    std::vector<AlchEffectEntry> effects; // repeated EFID/EFIT pairs, in record order
    std::string error;
};

// AlchemyItem::LoadMagicItemChunk: EDID, OBND, FULL, MODL, ICON, SCRI, DEST/DSTD (dropped until the destruction
// component exists), YNAM, ZNAM, ETYP, DATA and ENIT, plus the EFID/EFIT effect collection. Unknown tags are ignored,
// as the reference switch has no default case. A fixed-size chunk shorter than its reader is an error, not a default.
AlchFields decode_alch(const std::uint8_t* payload, std::size_t size);

struct AlchReferenceResolution
{
    bool missingScript = false;
    bool missingPickupSound = false;
    bool missingPutdownSound = false;
    bool missingWithdrawalEffect = false;
    bool missingConsumeSound = false;
};

class AlchemyItem : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 47;
    AlchemyItem() noexcept { set_form_type(kFormType); }
    explicit AlchemyItem(AlchFields fields);
    ~AlchemyItem() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& icon() const noexcept { return icon_; }
    FormId script() const noexcept { return script_; }
    FormId pickup_sound() const noexcept { return pickupSound_; }
    FormId putdown_sound() const noexcept { return putdownSound_; }
    std::int32_t equipment_type() const noexcept { return equipmentType_; }
    float weight() const noexcept { return weight_; }
    std::int32_t value() const noexcept { return value_; }
    std::uint8_t flags() const noexcept { return flags_; }
    FormId withdrawal_effect() const noexcept { return withdrawalEffect_; }
    float addiction_chance() const noexcept { return addictionChance_; }
    FormId consume_sound() const noexcept { return consumeSound_; }
    const std::vector<AlchEffectEntry>& effects() const noexcept { return effects_; }
    // Direct FormID slots resolved by AlchemyItem::InitItem; MagicItem effect-condition setup remains separate.
    AlchReferenceResolution resolve_direct_references(const FormRegistry& registry);

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    std::string icon_;
    FormId script_ = 0;
    FormId pickupSound_ = 0;
    FormId putdownSound_ = 0;
    std::int32_t equipmentType_ = -1;
    float weight_ = 0.0f;
    std::int32_t value_ = -1;
    std::uint8_t flags_ = 0;
    FormId withdrawalEffect_ = 0;
    float addictionChance_ = 0.0f;
    FormId consumeSound_ = 0;
    std::vector<AlchEffectEntry> effects_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_alch_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 47 with the factory. Safe to call more than once.
void register_alch_form();
