#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume

class FormRegistry;

// TESObjectREFR (form type 58), a placed reference.
//
// TESObjectREFR::Load (0x0055af90) requires NAME: it resolves the base object and returns base != 0, so a reference
// without one is dropped. DATA is 24 bytes: three floats of position then three floats of rotation in radians.
// XSCL is raw float bits, defaulting to 1.0. XESP, XOWN and XRNK are ExtraDataList chunks; this x64 data model keeps
// their wire values as FormIDs/integers instead of copying engine pointers or x86 extra-data layouts.
//
// InitItem (0x0055d760) wraps rotation Z with fmod(angle, 2*pi) and replaces a non-finite position or rotation with
// zero; the constructor applies both.
struct RefrFields
{
    std::string editorId;      // EDID
    BoundVolume bounds;        // OBND
    FormId base = 0;           // NAME, required
    bool hasTransform = false; // DATA
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation[3] = {0.0f, 0.0f, 0.0f};   // radians
    float scale = 1.0f;        // XSCL
    FormId enableParent = 0;   // XESP
    std::uint8_t enableParentFlags = 0;
    FormId owner = 0;          // XOWN (wire FormID, not a TESForm pointer)
    bool hasOwner = false;
    std::int32_t factionRank = 0; // XRNK
    bool hasFactionRank = false;
    std::string error;
};

// The portion of TESObjectREFR::LoadGame represented by the x64 model today.
struct RefrSaveState
{
    std::optional<std::uint32_t> formFlags;
    std::optional<float> scale;
};

RefrFields decode_refr(const std::uint8_t* payload, std::size_t size);

class TESObjectREFR : public FormBase
{
public:
    TESObjectREFR() noexcept { set_form_type(58); }
    explicit TESObjectREFR(RefrFields fields);
    ~TESObjectREFR() override = default;

    bool has_base() const noexcept { return base_ != 0; }
    FormId base() const noexcept { return base_; }
    FormBase* resolve_base(const FormRegistry& registry) const;
    bool has_transform() const noexcept { return hasTransform_; }
    const float* position() const noexcept { return position_; }
    const float* rotation() const noexcept { return rotation_; }
    float scale() const noexcept { return scale_; }
    FormId enable_parent() const noexcept { return enableParent_; }
    std::uint8_t enable_parent_flags() const noexcept { return enableParentFlags_; }
    FormId owner() const noexcept { return owner_; }
    bool has_owner() const noexcept { return hasOwner_; }
    FormBase* resolve_owner(const FormRegistry& registry) const;
    std::int32_t faction_rank() const noexcept { return factionRank_; }
    bool has_faction_rank() const noexcept { return hasFactionRank_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }

    // The override pair.
    void reset() noexcept;
    void assign(const RefrFields& fields);
    void apply_save_state(const RefrSaveState& state) noexcept;

    // InitItem's normalisation: non-finite vectors become zero, Z is wrapped into one turn.
    static void normalise(float* position, float* rotation) noexcept;

private:
    BoundVolume bounds_;
    FormId base_ = 0;
    bool hasTransform_ = false;
    float position_[3] = {0.0f, 0.0f, 0.0f};
    float rotation_[3] = {0.0f, 0.0f, 0.0f};
    float scale_ = 1.0f;
    FormId enableParent_ = 0;
    std::uint8_t enableParentFlags_ = 0;
    FormId owner_ = 0;
    bool hasOwner_ = false;
    std::int32_t factionRank_ = 0;
    bool hasFactionRank_ = false;
};

// Returns null for a non-empty record with no nonzero NAME; a zero-byte record is a deleted tombstone. The base FormID
// is resolved on demand through the registry and must name a TESBoundObject-derived form type.
FormBase* construct_refr_record(void* memory, const void* record, std::size_t recordBytes);

// References are allocated by ConstructObject/CreateReference, not the 104-case factory.
void register_refr_form();
