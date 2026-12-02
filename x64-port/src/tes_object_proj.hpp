#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared OBND layout

// BGSProjectile (PROJ, form type 51).
//
// Reference shape: TESBoundObject, TESFullName, TESModel, BGSPreloadable, BGSDestructibleObjectForm and the nested
// Properties Data block; the reference asserts 0xD0 with Data at 0x60, m_kProjectileModel at 0xB4 and m_eSoundLevel at
// 0xCC. The port keeps the values other subsystems read and lets the compiler choose the size. The separate
// muzzle-flash model (NAM1/NAM2) is not kept: the record's MODL path is the only model this class owns.
//
// BGSProjectile::Load is 0x004fd6f0, ResetFormData 0x004fd050, InitItem 0x004fd0c0, the constructor 0x004fce60 and
// Properties::InitializeDefaults 0x004fcc20. OBND reuses BoundVolume (TESBoundObject::LoadBoundData, 0x0050e810).

// What a PROJ record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
//
// DATA is a fixed 0x54-byte Properties block, read with ReadTypedData(apFile, &Data, 0x54) at 0x004fd6f0. Its layout is
// the reference ProjectileProperties struct: the 32-bit iFlags word splits into a 16-bit flag field at +0x00 and a
// 16-bit projectile type at +0x02, then floats and 32-bit FormIDs follow. Defaults are InitializeDefaults' values
// (iFlags 0x00010000 -> flags 0, type 1 "Missile").
struct ProjFields
{
    std::string editorId;                        // EDID
    std::string model;                           // MODL only; NAM1/NAM2 are the muzzle-flash model and its swaps
    BoundVolume bounds;                          // OBND
    std::string fullName;                        // FULL

    std::uint16_t flags = 0;                     // DATA +0x00; iFlags low word (Hitscan, Explosion, ...)
    std::uint16_t type = 1;                      // DATA +0x02; iFlags high word (1 = Missile)
    float gravity = 0.0f;                        // DATA +0x04; afGravity
    float speed = 1000.0f;                       // DATA +0x08; fSpeed
    float range = 10000.0f;                      // DATA +0x0c; fImpulseRadiusSquared
    FormId light = 0;                            // DATA +0x10; apTargetLight, TESObjectLIGH
    FormId muzzleFlashLight = 0;                 // DATA +0x14; m_pSecondLight, TESObjectLIGH
    float tracerChance = 0.0f;                   // DATA +0x18; ExplosionLightingData
    float explosionAltTriggerProximity = 0.0f;   // DATA +0x1c; LightExplosionSoundData
    float explosionAltTriggerTimer = 0.0f;       // DATA +0x20; AlphaFloatParameters
    FormId explosion = 0;                        // DATA +0x24; ExplosionFadeData, BGSExplosion
    FormId sound = 0;                            // DATA +0x28; m_pExplosionSound, TESSound
    float muzzleFlashDuration = 0.0f;            // DATA +0x2c; ExplosionEffectRecord
    float fadeDuration = 0.5f;                   // DATA +0x30; fFadeOutTime
    float impactForce = 0.0f;                    // DATA +0x34; fForce
    FormId countdownSound = 0;                   // DATA +0x38; m_pFirstSound, TESSound
    FormId disableSound = 0;                     // DATA +0x3c; m_pSecondSound, TESSound
    FormId defaultWeaponSource = 0;              // DATA +0x40; m_pProjectileWeapon, TESObjectWEAP
    float rotationX = 0.0f;                      // DATA +0x44; ProjectileWeaponDataWithTwoSounds
    float rotationY = 0.0f;                      // DATA +0x48; ProjectileWeaponDataWithOneSound
    float rotationZ = 0.0f;                      // DATA +0x4c; ProjectileWeaponData
    float bouncyMult = 1.0f;                     // DATA +0x50; m_fFourthProjectileValue

    std::uint8_t soundLevel = 1;                 // VNAM; anything above 3 is clamped to 1
    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL (MODT/MODD/MOSD/MODS are model data, not paths), DEST/DSTD (dropped until the
// destruction component exists), DATA, NAM1/NAM2 (muzzle-flash model, not kept) and VNAM. Unknown tags are ignored, as
// the reference has no default case. A fixed-size chunk shorter than its reader is an error rather than a default.
ProjFields decode_proj(const std::uint8_t* payload, std::size_t size);

class BGSProjectile : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 51;
    // DATA's serialized size; the reference passes exactly this to ReadTypedData.
    static constexpr std::size_t kDataSize = 0x54;

    BGSProjectile() noexcept { set_form_type(kFormType); }
    explicit BGSProjectile(ProjFields fields);
    ~BGSProjectile() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }

    std::uint16_t flags() const noexcept { return flags_; }
    std::uint16_t type() const noexcept { return type_; }
    float gravity() const noexcept { return gravity_; }
    float speed() const noexcept { return speed_; }
    float range() const noexcept { return range_; }
    FormId light() const noexcept { return light_; }
    FormId muzzle_flash_light() const noexcept { return muzzleFlashLight_; }
    float tracer_chance() const noexcept { return tracerChance_; }
    float explosion_alt_trigger_proximity() const noexcept { return explosionAltTriggerProximity_; }
    float explosion_alt_trigger_timer() const noexcept { return explosionAltTriggerTimer_; }
    FormId explosion() const noexcept { return explosion_; }
    FormId sound() const noexcept { return sound_; }
    float muzzle_flash_duration() const noexcept { return muzzleFlashDuration_; }
    float fade_duration() const noexcept { return fadeDuration_; }
    float impact_force() const noexcept { return impactForce_; }
    FormId countdown_sound() const noexcept { return countdownSound_; }
    FormId disable_sound() const noexcept { return disableSound_; }
    FormId default_weapon_source() const noexcept { return defaultWeaponSource_; }
    float rotation_x() const noexcept { return rotationX_; }
    float rotation_y() const noexcept { return rotationY_; }
    float rotation_z() const noexcept { return rotationZ_; }
    float bouncy_mult() const noexcept { return bouncyMult_; }
    std::uint8_t sound_level() const noexcept { return soundLevel_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;

    std::uint16_t flags_ = 0;
    std::uint16_t type_ = 1;
    float gravity_ = 0.0f;
    float speed_ = 1000.0f;
    float range_ = 10000.0f;
    FormId light_ = 0;
    FormId muzzleFlashLight_ = 0;
    float tracerChance_ = 0.0f;
    float explosionAltTriggerProximity_ = 0.0f;
    float explosionAltTriggerTimer_ = 0.0f;
    FormId explosion_ = 0;
    FormId sound_ = 0;
    float muzzleFlashDuration_ = 0.0f;
    float fadeDuration_ = 0.5f;
    float impactForce_ = 0.0f;
    FormId countdownSound_ = 0;
    FormId disableSound_ = 0;
    FormId defaultWeaponSource_ = 0;
    float rotationX_ = 0.0f;
    float rotationY_ = 0.0f;
    float rotationZ_ = 0.0f;
    float bouncyMult_ = 1.0f;
    std::uint8_t soundLevel_ = 1;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_proj_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 51 with the factory. Safe to call more than once.
void register_proj_form();
