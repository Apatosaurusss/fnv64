#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

// TESAmmoEffect (AMEF, form type 114). The reference loader is 0x00599d70 in the retail /Od
// src/fallout_shared/tesammoeffect.cpp unit. Its effect payload is retained as 12 fixed bytes because the current
// decomp exposes consumers but does not yet settle every field's meaning.
struct AmmoEffectFields
{
    std::string editorId;                  // EDID
    BoundVolume bounds;                    // OBND
    std::string fullName;                  // FULL
    std::array<std::uint8_t, 12> data{};    // DATA, exact serialized payload
    std::string error;
};

AmmoEffectFields decode_ammo_effect(const std::uint8_t* payload, std::size_t size);

class TESAmmoEffect final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 114;
    TESAmmoEffect() noexcept { set_form_type(kFormType); }
    explicit TESAmmoEffect(AmmoEffectFields fields);
    ~TESAmmoEffect() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::array<std::uint8_t, 12>& data() const noexcept { return data_; }

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string fullName_;
    std::array<std::uint8_t, 12> data_{};
};

FormBase* construct_ammo_effect_record(void* memory, const void* record, std::size_t recordBytes);
void register_ammo_effect_form();
