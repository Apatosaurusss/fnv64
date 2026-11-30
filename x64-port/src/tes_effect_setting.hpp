#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// EffectSetting (MGEF, form type 16). The reference class is 0xb0 bytes: TESForm + TESModel + TESDescription +
// TESFullName + TESIcon (0x50), two callback pointers (0x50/0x54), the 72-byte EffectSetting__EffectSettingData at
// 0x58, the BSSimpleList<EffectSetting*> counterEffects at 0xa0, m_iActorValue at 0xa8 and m_iEffectID at 0xac.
//
// EffectSetting::EffectSetting is 0x00407020, Load 0x00407ac0, InitItem 0x00407e50, SetEffectID 0x004078a0,
// GetArchetype 0x00810fd0 and EffectSetting__EffectSettingData::Endian 0x004078c0. The record carries EDID, FULL,
// DESC, ICON, MODL/MODT, DATA and the repeated 4-byte ESCE counter effects; OBND is handled by Load but is not part of
// xEdit's MGEF definition, so it is ignored here.
//
// The archetype lives inside DATA, not in a separate subrecord: it is the dword at data+0x40 (m_eEffectTypeItem), and
// actor value is the following dword at data+0x44. DATA is exactly 72 bytes on disk and in the x86 class, because
// every reference pointer is 32 bits:
//   +0x00 iFlags                  u32      0x01 hostile, 0x02 recover, 0x04 detrimental, 0x10 self, 0x20 touch,
//                                          0x40 target, 0x80 no duration, 0x100 no magnitude, 0x200 no area,
//                                          0x400 FX persist, 0x1000 gory visuals, 0x2000 display name only,
//                                          0x8000 radio broadcast, 0x80000 use skill, 0x100000 use attribute,
//                                          0x1000000 painless, 0x2000000 spray projectile, 0x4000000 bolt projectile,
//                                          0x8000000 no hit effect, 0x10000000 no death dispel, 0x200000 PLAYER_KNOWS
//   +0x04 m_fBaseCost             f32      xEdit "Base cost (Unused)"
//   +0x08 m_pAssociatedForm       FormId   meaning selected by the archetype (see below)
//   +0x0c m_iAssociatedSkill      s32      xEdit "Magic School (Unused)", ctor default -1
//   +0x10 m_iResistanceActorValue s32      xEdit "Resistance Type", ctor default -1
//   +0x14 m_sCounterEffectCount   u16      ESCE count
//   +0x16 unk16                   byte[2]  unused
//   +0x18 apTargetLight           FormId   LIGH
//   +0x1c fSpeed                  f32      projectile speed, ctor default 1.0
//   +0x20 m_pEffectShader         FormId   EFSH
//   +0x24 m_pEnchantEffectShader  FormId   EFSH; xEdit calls it "Object Display Shader"
//   +0x28 m_pCastSound            FormId   SOUN (xEdit "Effect sound")
//   +0x2c m_pBoltSound            FormId   SOUN
//   +0x30 m_pContactSound         FormId   SOUN (hit sound)
//   +0x34 m_pAreaEffectSound      FormId   SOUN
//   +0x38 m_fEnchantmentFactor    f32      ctor reads a game setting; 0 here because no settings are loaded
//   +0x3c m_fBarterFactor         f32      ctor reads a game setting; 0 here
//   +0x40 m_eEffectTypeItem       u32      raw EffectArchetypes::ArchetypeID (0..36)
//   +0x44 m_iAssociatedActorValue s32      ctor default -1; this is the disk actor value, not m_iActorValue at 0xa8
//
// EffectSetting::EffectSetting initializes flags 0, base cost 0, associated form 0, associated skill -1, resistance
// -1, counter count 0, speed 1.0, shaders/sounds 0, archetype 0 and actor value -1. Load's DATA case zeroes the whole
// block, restores speed 1.0 and then reads all 72 bytes, so an on-disk DATA overrides every constructor default except
// the two game-setting factors. Load also clears PLAYER_KNOWS (0x200000) after DATA; that is a runtime mutation, so
// the decoded flags keep the file value.
//
// The archetype chooses how the dword at +0x08 is interpreted: 1 script names SCPT, 18 bound item names WEAP/ARMO,
// 19 summon creature names CREA, and otherwise it is the "Assoc. Item" union (possibly an actor value). The port keeps
// the raw dword as associatedForm so no payload is lost, and exposes script_effect() only for archetype 1.
//
// DESC carries the description text. The reference does not copy it on load: TESDescription::ReadDescriptionFromFile
// (0x00482d50) stores apFile->GetOffset() in m_uiDescriptionFileOffset and TESDescription::GetDescription reads the
// text back lazily from that cursor. A memory decoder has the text itself, so EffectFields keeps the decoded string.
//
// ESCE is one 4-byte MGEF FormID per subrecord. The reference AddHead's each resolved effect onto counterEffects, so
// its traversal is the reverse of the record order; this data class stores record order (as the port does for
// EFID/EFIT) and, when any ESCE is present, rewrites counterEffectCount from the decoded list exactly as Load does.

// The raw EffectSetting__EffectSettingData::m_eEffectTypeItem values. The stored field stays std::uint32_t so an
// unknown or future value survives decoding unchanged.
enum class EffectArchetype : std::uint32_t
{
    valueModifier = 0,
    script = 1,
    dispel = 2,
    cureDisease = 3,
    absorb = 4,
    shield = 5,
    calm = 6,
    demoralize = 7,
    frenzy = 8,
    commandCreature = 9,
    commandHumanoid = 10,
    invisibility = 11,
    chameleon = 12,
    light = 13,
    darkness = 14,
    nightEye = 15,
    lock = 16,
    open = 17,
    boundItem = 18,
    summonCreature = 19,
    detectLife = 20,
    telekinesis = 21,
    disintegrateArmor = 22,
    disintegrateWeapon = 23,
    paralyze = 24,
    reanimate = 25,
    soulTrap = 26,
    turnUndead = 27,
    sunDamage = 28,
    vampirism = 29,
    cureParalysis = 30,
    cureAddiction = 31,
    curePoison = 32,
    concussion = 33,
    valueAndParts = 34,
    limbCondition = 35,
    turbo = 36,
};

// The decoded 72-byte DATA block. Defaults are the EffectSetting constructor's, not zero, for the signed fields.
struct EffectData
{
    std::uint32_t flags = 0;                 // +0x00 iFlags
    float baseCost = 0.0f;                   // +0x04 m_fBaseCost
    FormId associatedForm = 0;               // +0x08 m_pAssociatedForm, typed by archetype
    std::int32_t magicSchool = -1;           // +0x0c m_iAssociatedSkill
    std::int32_t resistance = -1;            // +0x10 m_iResistanceActorValue
    std::uint16_t counterEffectCount = 0;    // +0x14 m_sCounterEffectCount
    FormId light = 0;                        // +0x18 apTargetLight
    float projectileSpeed = 1.0f;            // +0x1c fSpeed
    FormId effectShader = 0;                 // +0x20 m_pEffectShader
    FormId enchantEffectShader = 0;          // +0x24 m_pEnchantEffectShader
    FormId castSound = 0;                    // +0x28 m_pCastSound
    FormId boltSound = 0;                    // +0x2c m_pBoltSound
    FormId hitSound = 0;                     // +0x30 m_pContactSound
    FormId areaSound = 0;                    // +0x34 m_pAreaEffectSound
    float enchantmentFactor = 0.0f;          // +0x38 m_fEnchantmentFactor
    float barterFactor = 0.0f;               // +0x3c m_fBarterFactor
    std::uint32_t archetype = 0;             // +0x40 m_eEffectTypeItem, raw ArchetypeID
    std::int32_t actorValue = -1;            // +0x44 m_iAssociatedActorValue
};

// What an MGEF record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form.
struct EffectFields
{
    std::string editorId;                  // EDID
    std::string fullName;                  // FULL
    std::string model;                     // MODL; MODT/MODD/MOSD/MODS are model data
    std::string icon;                      // ICON
    std::string description;               // DESC
    EffectData data;                       // DATA, 72 bytes
    std::vector<FormId> counterEffects;    // ESCE, in record order
    std::string error;
};

// Decodes EDID, FULL, MODL, ICON, DESC, DATA and ESCE. Unknown tags are ignored, as the reference switch has no
// default case. A DATA chunk shorter than 72 bytes or an ESCE chunk shorter than 4 is an error, not a default.
EffectFields decode_effect(const std::uint8_t* payload, std::size_t size);

class EffectSetting : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 16;
    static constexpr std::size_t kDataSize = 72;

    EffectSetting() noexcept { set_form_type(kFormType); }
    explicit EffectSetting(EffectFields fields);
    ~EffectSetting() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& model() const noexcept { return model_; }
    const std::string& icon() const noexcept { return icon_; }
    const std::string& description() const noexcept { return description_; }
    const EffectData& data() const noexcept { return data_; }

    std::uint32_t flags() const noexcept { return data_.flags; }
    float base_cost() const noexcept { return data_.baseCost; }
    FormId associated_form() const noexcept { return data_.associatedForm; }
    std::int32_t magic_school() const noexcept { return data_.magicSchool; }
    std::int32_t resistance() const noexcept { return data_.resistance; }
    std::uint16_t counter_effect_count() const noexcept { return data_.counterEffectCount; }
    FormId light() const noexcept { return data_.light; }
    float projectile_speed() const noexcept { return data_.projectileSpeed; }
    FormId effect_shader() const noexcept { return data_.effectShader; }
    FormId enchant_effect_shader() const noexcept { return data_.enchantEffectShader; }
    FormId cast_sound() const noexcept { return data_.castSound; }
    FormId bolt_sound() const noexcept { return data_.boltSound; }
    FormId hit_sound() const noexcept { return data_.hitSound; }
    FormId area_sound() const noexcept { return data_.areaSound; }
    float enchantment_factor() const noexcept { return data_.enchantmentFactor; }
    float barter_factor() const noexcept { return data_.barterFactor; }
    std::int32_t actor_value() const noexcept { return data_.actorValue; }

    // The raw archetype, exactly as stored at DATA+0x40.
    std::uint32_t archetype() const noexcept { return data_.archetype; }
    bool is_script_effect() const noexcept
    {
        return data_.archetype == static_cast<std::uint32_t>(EffectArchetype::script);
    }
    // DATA+0x08 only when the archetype makes it a SCPT reference; zero otherwise.
    FormId script_effect() const noexcept { return is_script_effect() ? data_.associatedForm : 0; }

    const std::vector<FormId>& counter_effects() const noexcept { return counterEffects_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::string model_;
    std::string icon_;
    std::string description_;
    EffectData data_;
    std::vector<FormId> counterEffects_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_effect_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 16 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_effect_form();
