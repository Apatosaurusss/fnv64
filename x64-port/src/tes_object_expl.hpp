#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

// BGSExplosion (EXPL, form type 81).
//
// Reference shape: TESBoundObject, TESFullName, TESModel, TESEnchantableForm, TESImageSpaceModifiableForm and the
// ExplosionEffectSettings Data block; the reference asserts 0xa8, with Data at 0x74 and pImpactPlacedObject at 0x70.
// The port keeps the decoded values and lets the compiler choose the size.
//
// Entry points: BGSExplosion::BGSExplosion 0x004fabf0, ResetFormData 0x004fade0, InitExplosionData 0x004faa20,
// Load 0x004fb0d0 and InitItem 0x004fae10. OBND reuses BoundVolume (TESBoundObject::LoadBoundData, 0x0050e810).
//
// DATA is the fixed 52-byte (0x34) ExplosionEffectSettings block that Load hands to ReadTypedData:
//   0x00 float  force
//   0x04 float  damage
//   0x08 float  radius
//   0x0c FormID light                    (LIGH)
//   0x10 FormID sound 1                  (SOUN)
//   0x14 uint32 flags                     (0x01 Radius in BS Units, 0x02 Always Uses World Orientation,
//                                         0x04 Knock Down - Always, 0x08 Knock Down - By Formula,
//                                         0x10 Ignore LOS Check, 0x20 Push Explosion Source Ref Only,
//                                         0x40 Ignore Image Space Swap)
//   0x18 float  IS radius
//   0x1c FormID impact data set          (IPDS)
//   0x20 FormID sound 2                  (SOUN)
//   0x24 float  radiation level
//   0x28 float  radiation dissipation time
//   0x2c float  radiation radius
//   0x30 uint32 sound level               (SOUND_LEVEL; InitExplosionData leaves 1)
//
// FNV's block stores the light and first sound as FormIDs at +0x0c/+0x10. It has no vertical or horizontal offset
// fields; those belong to the later games' explosion data. A chunk shorter than 0x34 is an error. Extra trailing
// bytes are not read, because ReadTypedData consumes exactly 0x34.
//
// The other links Load reads: EITM/ENAM object effect (TESEnchantableForm at +0x54) with its EAMT/ANAM capacity,
// MNAM image space modifier (IMAD), and INAM placed impact object (+0x70).

// What an EXPL record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ExplFields
{
    std::string editorId;                        // EDID
    std::string model;                           // MODL only; MODT/MODD/MOSD/MODS are model data, not paths
    BoundVolume bounds;                          // OBND
    std::string fullName;                        // FULL

    FormId enchantment = 0;                      // EITM/ENAM; TESEnchantableForm's object effect
    std::uint16_t enchantmentAmount = 0;         // EAMT/ANAM; TESEnchantableForm's capacity
    FormId imageSpaceModifier = 0;               // MNAM; IMAD

    float force = 0.0f;                          // DATA +0x00
    float damage = 0.0f;                         // DATA +0x04
    float radius = 0.0f;                         // DATA +0x08
    FormId light = 0;                            // DATA +0x0c
    FormId sound1 = 0;                           // DATA +0x10
    std::uint32_t flags = 0;                     // DATA +0x14
    float isRadius = 0.0f;                       // DATA +0x18
    FormId impactDataSet = 0;                    // DATA +0x1c
    FormId sound2 = 0;                           // DATA +0x20
    float radiationLevel = 0.0f;                 // DATA +0x24
    float radiationDissipationTime = 0.0f;       // DATA +0x28
    float radiationRadius = 0.0f;                // DATA +0x2c
    std::uint32_t soundLevel = 1;                // DATA +0x30; constructor default 1

    FormId placedImpactObject = 0;               // INAM
    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL, EITM/ENAM, EAMT/ANAM, MNAM, DATA and INAM. Unknown tags are ignored, as the
// reference switch has no default case. Missing optional tags keep their defaults. A fixed-size chunk shorter than its
// reader is an error rather than a default.
ExplFields decode_expl(const std::uint8_t* payload, std::size_t size);

class BGSExplosion : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 81;
    // DATA's serialized size; the reference passes exactly this to ReadTypedData.
    static constexpr std::size_t kDataSize = 0x34;

    BGSExplosion() noexcept { set_form_type(kFormType); }
    explicit BGSExplosion(ExplFields fields);
    ~BGSExplosion() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }

    FormId enchantment() const noexcept { return enchantment_; }
    std::uint16_t enchantment_amount() const noexcept { return enchantmentAmount_; }
    FormId image_space_modifier() const noexcept { return imageSpaceModifier_; }

    float force() const noexcept { return force_; }
    float damage() const noexcept { return damage_; }
    float radius() const noexcept { return radius_; }
    FormId light() const noexcept { return light_; }
    FormId sound1() const noexcept { return sound1_; }
    std::uint32_t flags() const noexcept { return flags_; }
    float is_radius() const noexcept { return isRadius_; }
    FormId impact_data_set() const noexcept { return impactDataSet_; }
    FormId sound2() const noexcept { return sound2_; }
    float radiation_level() const noexcept { return radiationLevel_; }
    float radiation_dissipation_time() const noexcept { return radiationDissipationTime_; }
    float radiation_radius() const noexcept { return radiationRadius_; }
    std::uint32_t sound_level() const noexcept { return soundLevel_; }

    FormId placed_impact_object() const noexcept { return placedImpactObject_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;

    FormId enchantment_ = 0;
    std::uint16_t enchantmentAmount_ = 0;
    FormId imageSpaceModifier_ = 0;

    float force_ = 0.0f;
    float damage_ = 0.0f;
    float radius_ = 0.0f;
    FormId light_ = 0;
    FormId sound1_ = 0;
    std::uint32_t flags_ = 0;
    float isRadius_ = 0.0f;
    FormId impactDataSet_ = 0;
    FormId sound2_ = 0;
    float radiationLevel_ = 0.0f;
    float radiationDissipationTime_ = 0.0f;
    float radiationRadius_ = 0.0f;
    std::uint32_t soundLevel_ = 1;

    FormId placedImpactObject_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_expl_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 81 with the factory. Safe to call more than once.
void register_expl_form();
