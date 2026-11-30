#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

// IngredientItem (INGR, form type 29). The reference asserts 0xa4.
//
// Reference shape: MagicItemObject (TESBoundObject + MagicItem), TESModelTextureSwap, TESIcon, TESScriptableForm,
// TESWeightForm, BGSEquipType and BGSDestructibleObjectForm. The port keeps the values other subsystems read and lets
// the compiler choose the size.
//
// Load path: MagicItemObject::Load (0x0040c650) reads EDID, OBND, FULL, EFID/EFIT (through EffectItemList::Load,
// 0x00405760), then LoadMagicItemChunk (IngredientItem::LoadMagicItemChunk, 0x00409da0) reads MODL, ICON, SCRI,
// DEST/DSTD, ETYP and DATA. DATA goes through MagicItemObject::Load's typed-data branch into GetData/GetDataSize, which
// for INGR is the 8-byte value/weight pair (value dword then weight float). ResetFormData is 0x00409c40 and InitItem
// 0x00409d40.

// EffectItem::Load (0x00404120) reads a 20-byte MagicEffectEntry from EFIT: magnitude, area, payload/duration, range
// and associated actor value, each an int32. EFID supplies the EffectSetting FormID and starts a new entry; EFIT fills
// the most recent one. The file can list more entries, but an ingredient exposes four slots.
struct IngrEffectEntry
{
    FormId effect = 0;                         // EFID
    std::int32_t magnitude = 0;                // EFIT +0x00, data.m_iMagnitude
    std::int32_t area = 0;                     // EFIT +0x04, data.m_iArea
    std::int32_t duration = 0;                 // EFIT +0x08, data.m_iPayloadInteger
    std::int32_t range = 0;                    // EFIT +0x0c, data.m_eRange
    std::int32_t actorValue = -1;              // EFIT +0x10, data.m_eAssociatedActorValue (MagicEffectEntry ctor)
};

inline constexpr std::size_t kIngrMaxEffects = 4;

// What an INGR record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct IngrFields
{
    std::string editorId;                                      // EDID
    std::string model;                                         // MODL only
    BoundVolume bounds;                                        // OBND, 12-byte ShortPoint3 pair
    std::string fullName;                                      // FULL
    FormId script = 0;                                         // SCRI
    std::int32_t value = 0;                                    // DATA low dword (TESValueForm)
    float weight = 0.0f;                                       // DATA high dword (TESWeightForm)
    std::string icon;                                          // ICON
    std::array<IngrEffectEntry, kIngrMaxEffects> effects{};    // EFID/EFIT, in file order
    std::size_t effectCount = 0;
    std::string error;
};

// Decodes the payload. Unknown tags are skipped, as the reference switch has no default case. A short OBND, SCRI, DATA,
// EFID or EFIT is an error rather than a default. Effects past the fourth slot are dropped without failing the record.
IngrFields decode_ingr(const std::uint8_t* payload, std::size_t size);

class IngredientItem : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 29;
    IngredientItem() noexcept { set_form_type(kFormType); }
    explicit IngredientItem(IngrFields fields);
    ~IngredientItem() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId script() const noexcept { return script_; }
    std::int32_t value() const noexcept { return value_; }
    float weight() const noexcept { return weight_; }
    const std::string& icon() const noexcept { return icon_; }
    std::size_t effect_count() const noexcept { return effectCount_; }
    const std::array<IngrEffectEntry, kIngrMaxEffects>& effects() const noexcept { return effects_; }
    const IngrEffectEntry& effect(std::size_t index) const noexcept { return effects_[index]; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    FormId script_ = 0;
    std::int32_t value_ = 0;
    float weight_ = 0.0f;
    std::string icon_;
    std::array<IngrEffectEntry, kIngrMaxEffects> effects_{};
    std::size_t effectCount_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_ingr_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 29 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_ingr_form();
