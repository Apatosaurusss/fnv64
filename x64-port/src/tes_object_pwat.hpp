#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI/TREE

// BGSPlaceableWater (PWAT, form type 35).
//
// Reference shape: TESBoundObject (0x30) + TESModel (0x18) + PlaceableWaterData (8 bytes at +0x48); the reference
// asserts 0x50. The port keeps the values a record supplies - editor ID, model path, bound volume, the owning water
// FormId and the water flag word - and lets the compiler choose the size.
//
// BGSPlaceableWater::LoadForm is 0x004fc540, the constructor 0x004fc1b0, ResetFormData 0x004fc2e0, InitItem 0x004fc4b0
// and Save 0x004fc7b0. LoadForm's switch is EDID, OBND, MODL/MODT, DATA and DNAM. OBND reuses BoundVolume, whose radius
// is BoundVolume::radius (TESBoundObject::GetBoundSize, 0x0050ebf0).

// ResetFormData's flag word: reflection (0x1), reflects land (0x4), reflects LOD land (0x8), reflects sky (0x40),
// refraction (0x200), refracts land (0x800) and depth (0x10000000); automatic water (0x40000000), object tex coords
// (0x20000000), LOD buildings (0x10) and underwater fog (0x80000000) stay clear, because SetUnderwaterFog stores the
// inverse of its argument.
inline constexpr std::uint32_t kPwatDefaultFlags = 0x10000a4du;

// What LoadForm's DATA case leaves behind: it zeroes the flags and calls only the seven setters above, so unlike
// ResetFormData it does not restore the depth bit.
inline constexpr std::uint32_t kPwatDataFlags = 0x00000a4du;

// What a PWAT record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct PwatFields
{
    std::string editorId;                     // EDID
    std::string model;                        // MODL
    BoundVolume bounds;                       // OBND
    FormId water = 0;                         // DATA/DNAM; PlaceableWaterData::m_pOwningWater
    std::uint32_t flags = kPwatDefaultFlags;  // DNAM/DATA; PlaceableWaterData::flags
    std::string error;
};

// LoadForm's switch: EDID, OBND, MODL, DATA and DNAM. MODT is the texture list, MODD/MOSD are model flags and MODS is
// the texture-swap list, so none of them is a path and all are skipped; only MODL is read as a string. Unknown tags are
// ignored, as the reference switch has no default case. DATA and DNAM are 8-byte payloads:
//
//   DATA  the reference reads eight bytes, keeps only the second word as the owning water form, discards the first word
//         and writes the Load defaults (kPwatDataFlags).
//   DNAM  the reference reads eight bytes into PlaceableWaterData: flags word first, owning water form second, both
//         overwrite the current values.
//
// A fixed-size chunk shorter than its reader (OBND 12, DATA/DNAM 8) is malformed rather than a default.
PwatFields decode_pwat(const std::uint8_t* payload, std::size_t size);

class BGSPlaceableWater : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 35;
    BGSPlaceableWater() noexcept { set_form_type(kFormType); }
    explicit BGSPlaceableWater(PwatFields fields);
    ~BGSPlaceableWater() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    FormId water() const noexcept { return water_; }
    std::uint32_t flags() const noexcept { return flags_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    FormId water_ = 0;
    std::uint32_t flags_ = kPwatDefaultFlags;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_pwat_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 35 with the factory. Safe to call more than once; a duplicate registration is refused.
void register_pwat_form();
