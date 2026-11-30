#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

// TESObjectLIGH (form type 30), ported the same way as TESObjectSTAT.
//
// Reference shape (include/TESObjectLIGH.h, reference size 0xc8): TESBoundAnimObject, TESFullName,
// TESModelTextureSwap, TESIcon, BGSMessageIcon, TESScriptableForm, TESWeightForm, TESValueForm,
// BGSDestructibleObjectForm, then LightSourceData data at 0x9c, fFade at 0xb4, m_pSound at 0xb8 and
// EmittanceColor at 0xbc (LightSourceData.h, 24 bytes). The port keeps the decoded values, not the
// component objects or the x86 offsets.
//
// DATA (tag 0x41544144) is the LightSourceData that TESObjectLIGH::ResetFormData (0x0050c990)
// clears with `memset(&data, 0, 0x18)` and that TESObjectLIGH::Load (0x0050caf0) feeds to
// TESForm::LoadData (0x004861f0) with a 24-byte limit:
//   0x00 int32  time        (dropped: save-game bookkeeping)
//   0x04 uint32 radius
//   0x08 uint8  colour[4]   R, G, B, unused - GenDynamic (0x0050d810) reads the low three bytes
//   0x0c uint32 flags       bit 0 Dynamic (GetDynamic, 0x0050dd90), 0x20 Off By Default
//   0x10 float  falloff exponent (0 is replaced by 1.0 after the chunk is read)
//   0x14 float  FOV         (dropped)
// The generic tail of TESForm::LoadData then consumes the TESValueForm at 0x8c from DATA+0x18 and
// the TESWeightForm from DATA+0x1c when the chunk is long enough. The port keeps the value and drops
// the weight. DATA shorter than 24 bytes cannot fill LightSourceData and is an error.
//
// FNAM is not the falloff exponent: Load does `GetChunkData((unsigned int*)&fFade)` straight into
// the float at 0xb4, and SaveLight writes it with _FUN_00485910(0x4d414e46, fFade). FNAM is the
// 4-byte fade value. SNAM is a 4-byte FormID stored raw into m_pSound.
//
// EDID, FULL and MODL are the strings; OBND is optional. MODT (texture list), MODD/MOSD (model
// flags), MODS (texture swaps), ICON/MICO, SCRI and DEST are not consumed yet, matching the STAT port.

// What a LIGH record supplies. Decoded separately from the object so the record can be checked
// without constructing a form, which is also how the bulk path counts failures.
struct LighFields
{
    std::string editorId;
    std::string model;
    BoundVolume bounds;
    std::string fullName;
    std::array<std::uint8_t, 4> colour{};   // DATA+0x08, in file order (R, G, B, unused)
    std::uint32_t radius = 0;               // DATA+0x04
    std::uint32_t flags = 0;                // DATA+0x0c
    float falloffExponent = 0.0f;           // DATA+0x10; 1.0 when the chunk has zero
    float fade = 1.0f;                      // FNAM; ResetFormData (0x0050c990) starts at 1.0
    FormId sound = 0;                       // SNAM
    std::int32_t value = 0;                 // DATA+0x18 (TESValueForm 0x8c) when present
    std::string error;
};

// TESObjectLIGH::Load (0x0050caf0): EDID, OBND, FULL, MODL, DATA, FNAM, SNAM. Unknown tags are
// ignored, as the reference switch has no default case. Missing optional tags keep their defaults.
LighFields decode_ligh(const std::uint8_t* payload, std::size_t size);

class TESObjectLIGH : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 30;
    TESObjectLIGH() noexcept { set_form_type(kFormType); }
    explicit TESObjectLIGH(LighFields fields);
    ~TESObjectLIGH() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::array<std::uint8_t, 4>& colour() const noexcept { return colour_; }
    std::uint32_t radius() const noexcept { return radius_; }
    std::uint32_t light_flags() const noexcept { return flags_; }
    float falloff_exponent() const noexcept { return falloffExponent_; }
    float fade() const noexcept { return fade_; }
    FormId sound() const noexcept { return sound_; }
    std::int32_t value() const noexcept { return value_; }

    // TESObjectLIGH::GetDynamic (0x0050dd90) tests bit 0 of the DATA flags.
    bool is_dynamic() const noexcept { return (flags_ & 1) != 0; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    std::array<std::uint8_t, 4> colour_{};
    std::uint32_t radius_ = 0;
    std::uint32_t flags_ = 0;
    float falloffExponent_ = 0.0f;
    float fade_ = 1.0f;
    FormId sound_ = 0;
    std::int32_t value_ = 0;
};

// The factory entry: decodes the record and constructs the object in place. Registers type 30.
FormBase* construct_ligh_record(void* memory, const void* record, std::size_t recordBytes);

// Registers LIGH with the factory. Separate from register_builtin_forms so the STAT port and this
// one can be wired independently; registering twice is refused by the factory, which is harmless.
void register_ligh_form();
