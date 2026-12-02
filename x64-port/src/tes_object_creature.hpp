#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI/CONT

// TESCreature (CREA, form type 43).
//
// Reference shape: TESActorBase, TESAttackDamageForm and TESModelList (include/TESCreature.h asserts 0x160). The port
// keeps the values a record supplies and lets the compiler choose the object size.
//
// Reference entry points: TESCreature::LoadForm 0x005f7ec0, constructor 0x005f7230, ResetFormData 0x005f7a40,
// SaveForm 0x005f7c20, ClearData 0x005f7b80. ResetFormData supplies the defaults used here: DATA bytes 50/50/50,
// attack reach 32, base scale 1.0, blood impact material 6 and sound level 1.
//
// What CREA actually has on disk (fopdoc FalloutNV/CREA):
//   EDID cstring, OBND 12, FULL cstring, MODL/MODT/MODD/MOSD/MODS, SCRI 4, CNTO 8 + COED, SPEL 4, EITM 4, EAMT 2,
//   NIFZ/NIFT, ACBS 24, SNAM 8, INAM 4, VTCK 4, TPLT 4, DEST/DSTD, AIAD 20, PKID 4, KFFZ, DATA 17, RNAM 1,
//   ZNAM 4, PNAM 4, TNAM 4, BNAM 4, WNAM 4, NAM4 4, NAM5 4, CSCR 4, CSDT 4 + CSDI 4 + CSDC 1, CNAM 4, LNAM 4.
//
// There is no race link in CREA. The reference's RNAM handler is the one-byte attack reach (the four-byte legacy
// spelling is read as a uint32 and truncated); the creature's type is the first byte of DATA. The port therefore calls
// the type/state fields out explicitly below rather than inventing a race field.

// DATA, as the reference keeps it. TESForm::ReadTypedData(..., 4) at 0x005f7ec0 reads only the first four bytes of the
// 17-byte CREA DATA chunk into TESCreature::Data, a four-byte TypedData (type, combat, magic, stealth). The remaining
// health/damage/SPECIAL bytes are not mirrored by this data class and are ignored, exactly as the reference ignores
// them in Data. ResetFormData starts the three skill bytes at 50.
struct CreatureData
{
    static constexpr std::size_t kWireSize = 4;
    std::uint8_t type = 0;          // DATA+0x00, TypedData::eType (0 Animal, 1 Mutated Animal, ..., 7 Giant)
    std::uint8_t combatSkill = 50;  // DATA+0x01
    std::uint8_t magicSkill = 50;   // DATA+0x02
    std::uint8_t stealthSkill = 50; // DATA+0x03
};

static_assert(sizeof(CreatureData) == CreatureData::kWireSize, "DATA mirror is the reference's four-byte TypedData");

// ACBS. The reference reads 0x18 (24) bytes into ActorBaseAttributes (TESActorBaseData::LoadForm, and Save writes
// 0x18). FalloutNV.esm confirms it: all 500 CREA records sampled carry a 24-byte ACBS. The requested 28-byte
// record-format figure does not match the retail loader, so no four-byte pad is invented; a 28-byte chunk is accepted
// and its trailing four bytes are ignored, exactly as the reference's 24-byte read would.
//
// The justified fields are ActorBaseAttributes:
//   +0x00 uint32 flags          +0x0c uint16 calc max
//   +0x04 uint16 fatigue        +0x0e uint16 speed multiplier
//   +0x06 uint16 barter gold    +0x10 float  karma
//   +0x08 uint16 level          +0x14 uint16 disposition
//   +0x0a uint16 calc min       +0x16 uint16 template flags
// TESCreature::LoadForm clears +0x06 after reading ACBS, so it is not exposed.
inline constexpr std::size_t kCreatureAcbsBytes = 24;

struct CreatureActorBaseData
{
    std::uint32_t flags = 0;           // +0x00; actor flags
    std::uint16_t fatigue = 0;         // +0x04
    std::uint16_t level = 0;           // +0x08
    std::uint16_t calcLevelMin = 0;    // +0x0a
    std::uint16_t calcLevelMax = 0;    // +0x0c
    std::uint16_t speedMultiplier = 0; // +0x0e
    float karma = 0.0f;                // +0x10
    std::uint16_t disposition = 0;     // +0x14
    std::uint16_t templateFlags = 0;   // +0x16
};

// SNAM is eight bytes: a FormId, the rank byte and two trailing bytes (CreatureFactionEntry in the reference).
struct CreatureFaction
{
    FormId faction = 0;
    std::uint8_t rank = 0;
    std::uint8_t unknown05 = 0;
    std::uint16_t unknown06 = 0;
};

// CSDT/CSDI/CSDC is a repeated optional block. CSDT selects the type, CSDI is the sound FormId and CSDC is its
// chance. The reference keeps this in CreatureSounds and starts with soundType -1, so an entry without a preceding
// CSDT keeps -1. The block is not required to construct a creature.
struct CreatureSound
{
    std::int32_t type = -1;
    FormId sound = 0;
    std::uint8_t chance = 0;
};

// What a CREA record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form.
struct CreatureFields
{
    std::string editorId;                       // EDID
    std::string fullName;                       // FULL
    std::string model;                          // MODL only; MODT/MODD/MOSD/MODS are not paths
    BoundVolume bounds;                         // OBND, 12 bytes
    CreatureData data;                          // DATA, first four bytes
    std::array<std::uint8_t, kCreatureAcbsBytes> acbs{}; // raw 24-byte ACBS
    CreatureActorBaseData actorBase;            // decoded ACBS
    std::uint8_t attackReach = 32;              // RNAM, one byte (four-byte legacy truncated to the low byte)
    float baseScale = 1.0f;                     // BNAM
    float footWeight = 0.0f;                    // WNAM; reference default is gCreatureFootWeight (not recovered)
    float turnSpeed = 0.0f;                     // TNAM
    std::uint32_t bloodImpactMaterial = 6;      // NAM4
    std::uint32_t soundLevel = 1;               // NAM5; values above 3 become 1
    FormId script = 0;                          // SCRI
    FormId unarmedAttackEffect = 0;             // EITM
    std::uint16_t unarmedAttackAnimation = 0;   // EAMT
    FormId combatStyle = 0;                     // ZNAM
    FormId bodyPartData = 0;                    // PNAM
    FormId impactDataSet = 0;                   // CNAM
    FormId meleeWeaponList = 0;                 // LNAM; a FormId to a FLST, never an inline list
    FormId soundCreature = 0;                   // CSCR; creature whose sounds are inherited
    FormId deathItem = 0;                       // INAM
    FormId voiceType = 0;                       // VTCK
    FormId templateForm = 0;                    // TPLT
    std::vector<FormId> actorSpells;             // SPEL, in file order
    std::vector<CreatureFaction> factions;       // SNAM, in file order
    std::vector<CreatureSound> sounds;           // CSDT/CSDI/CSDC, in file order
    std::string error;
};

// TESCreature::LoadForm (0x005f7ec0) handles EDID, OBND, FULL, MODL/MODT, SCRI, CNTO/COED, SPEL, EITM, EAMT, AIAD,
// PKID, SNAM, INAM, VTCK, TPLT, ACBS, KFFZ, NIFZ/NIFT, DEST/DSTD, DATA, NAM0/NAM1, NAMB, NAMW, NAMT, NAM4, NAM5,
// RNAM, CSCR, CSDT, CSDI/CSDC, ZNAM, PNAM, CNAM and LNAM. Unknown tags are ignored because the reference switch has no
// default case.
//
// The port decodes the fields above. It skips CNTO/COED, AIAD, PKID, KFFZ, NIFZ/NIFT, DEST/DSTD and NAM0/NAM1, which
// belong to components that are not part of this data class. A fixed-size chunk shorter than its reader is an error
// rather than a default (OBND 12, ACBS 24, DATA 4, EITM/SCRI/... 4, EAMT 2, SNAM 8, RNAM 1, CSDC 1).
CreatureFields decode_creature(const std::uint8_t* payload, std::size_t size);

// The attack/sound lists are not required subrecords for construction:
//   - EITM + EAMT are the optional unarmed attack effect/animation pair.
//   - LNAM is a single FormId pointing at a melee weapon FLST; it is optional.
//   - CSDT/CSDI/CSDC is the optional repeated creature-sound block.
// A CREA with only EDID still constructs; missing optional tags keep the ResetFormData defaults.
class TESCreature : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 43;
    TESCreature() noexcept { set_form_type(kFormType); }
    explicit TESCreature(CreatureFields fields);
    ~TESCreature() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const CreatureData& data() const noexcept { return data_; }
    const std::array<std::uint8_t, kCreatureAcbsBytes>& acbs() const noexcept { return acbs_; }
    const CreatureActorBaseData& actor_base() const noexcept { return actorBase_; }
    std::uint8_t creature_type() const noexcept { return data_.type; }
    std::uint8_t attack_reach() const noexcept { return attackReach_; }
    float base_scale() const noexcept { return baseScale_; }
    float foot_weight() const noexcept { return footWeight_; }
    float turn_speed() const noexcept { return turnSpeed_; }
    std::uint32_t blood_impact_material() const noexcept { return bloodImpactMaterial_; }
    std::uint32_t sound_level() const noexcept { return soundLevel_; }
    FormId script() const noexcept { return script_; }
    FormId unarmed_attack_effect() const noexcept { return unarmedAttackEffect_; }
    std::uint16_t unarmed_attack_animation() const noexcept { return unarmedAttackAnimation_; }
    FormId combat_style() const noexcept { return combatStyle_; }
    FormId body_part_data() const noexcept { return bodyPartData_; }
    FormId impact_data_set() const noexcept { return impactDataSet_; }
    FormId melee_weapon_list() const noexcept { return meleeWeaponList_; }
    FormId sound_creature() const noexcept { return soundCreature_; }
    FormId death_item() const noexcept { return deathItem_; }
    FormId voice_type() const noexcept { return voiceType_; }
    FormId template_form() const noexcept { return templateForm_; }
    const std::vector<FormId>& actor_spells() const noexcept { return actorSpells_; }
    const std::vector<CreatureFaction>& factions() const noexcept { return factions_; }
    const std::vector<CreatureSound>& sounds() const noexcept { return sounds_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::string model_;
    BoundVolume bounds_;
    CreatureData data_;
    std::array<std::uint8_t, kCreatureAcbsBytes> acbs_{};
    CreatureActorBaseData actorBase_;
    std::uint8_t attackReach_ = 32;
    float baseScale_ = 1.0f;
    float footWeight_ = 0.0f;
    float turnSpeed_ = 0.0f;
    std::uint32_t bloodImpactMaterial_ = 6;
    std::uint32_t soundLevel_ = 1;
    FormId script_ = 0;
    FormId unarmedAttackEffect_ = 0;
    std::uint16_t unarmedAttackAnimation_ = 0;
    FormId combatStyle_ = 0;
    FormId bodyPartData_ = 0;
    FormId impactDataSet_ = 0;
    FormId meleeWeaponList_ = 0;
    FormId soundCreature_ = 0;
    FormId deathItem_ = 0;
    FormId voiceType_ = 0;
    FormId templateForm_ = 0;
    std::vector<FormId> actorSpells_;
    std::vector<CreatureFaction> factions_;
    std::vector<CreatureSound> sounds_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_creature_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 43 with the factory. Safe to call more than once; a second registration is refused by the factory.
void register_creature_form();
