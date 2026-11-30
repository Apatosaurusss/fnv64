#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

class FormRegistry;
class TESAmmoEffect;

// TESAmmo (AMMO, form type 41). Reference LoadForm is 0x00502cd0 in the single retail /Od
// src/fallout_shared/tesammo.cpp unit. Its x86 AmmoProjectileData has pointer members; plugin DAT2 stores 32-bit
// FormIDs in those slots, so the x64 model retains the serialized IDs until a registry resolves them.
struct AmmoFields
{
    std::string editorId;                  // EDID
    BoundVolume bounds;                    // OBND
    std::string fullName;                  // FULL
    std::string model;                     // MODL only
    std::string icon;                      // ICON
    std::string messageIcon;               // MICO
    FormId script = 0;                     // SCRI
    FormId pickupSound = 0;                // YNAM
    FormId putdownSound = 0;               // ZNAM
    std::uint8_t projectileFlags = 0;      // DAT2 byte 0
    FormId projectile = 0;                // DAT2 +4, BGSProjectile FormID
    float projectileSpeed = 0.0f;          // DAT2 +8
    FormId shellCasing = 0;                // DAT2 +12, TESForm FormID
    float damageMultiplier = 0.0f;         // DAT2 +16
    float speed = 0.0f;                    // DATA +0
    std::uint8_t flags = 0;                // DATA +4
    std::string description;               // ONAM
    std::string abbreviation;              // QNAM
    std::vector<FormId> effects;           // repeated RLIC links, in record order
    std::string error;
};

AmmoFields decode_ammo(const std::uint8_t* payload, std::size_t size);

class TESAmmo final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 41;
    TESAmmo() noexcept { set_form_type(kFormType); }
    explicit TESAmmo(AmmoFields fields);
    ~TESAmmo() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& model() const noexcept { return model_; }
    const std::string& icon() const noexcept { return icon_; }
    const std::string& message_icon() const noexcept { return messageIcon_; }
    FormId script() const noexcept { return script_; }
    FormId pickup_sound() const noexcept { return pickupSound_; }
    FormId putdown_sound() const noexcept { return putdownSound_; }
    std::uint8_t projectile_flags() const noexcept { return projectileFlags_; }
    FormId projectile() const noexcept { return projectile_; }
    float projectile_speed() const noexcept { return projectileSpeed_; }
    FormId shell_casing() const noexcept { return shellCasing_; }
    float damage_multiplier() const noexcept { return damageMultiplier_; }
    float speed() const noexcept { return speed_; }
    std::uint8_t flags() const noexcept { return flags_; }
    const std::string& description() const noexcept { return description_; }
    const std::string& abbreviation() const noexcept { return abbreviation_; }
    const std::vector<FormId>& effects() const noexcept { return effects_; }

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string fullName_;
    std::string model_;
    std::string icon_;
    std::string messageIcon_;
    FormId script_ = 0;
    FormId pickupSound_ = 0;
    FormId putdownSound_ = 0;
    std::uint8_t projectileFlags_ = 0;
    FormId projectile_ = 0;
    float projectileSpeed_ = 0.0f;
    FormId shellCasing_ = 0;
    float damageMultiplier_ = 0.0f;
    float speed_ = 0.0f;
    std::uint8_t flags_ = 0;
    std::string description_;
    std::string abbreviation_;
    std::vector<FormId> effects_;
};

FormBase* construct_ammo_record(void* memory, const void* record, std::size_t recordBytes);
void register_ammo_form();
// Resolve already load-order-normalized effect FormIDs without storing addresses in serialized fields.
std::vector<TESAmmoEffect*> resolve_ammo_effects(const TESAmmo& ammo, const FormRegistry& registry);
