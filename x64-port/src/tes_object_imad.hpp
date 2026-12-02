#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESImageSpaceModifier (form type 84, IMAD).
//
// The record name is a trap: IMOD (type 103) is the Item Mod inventory record, not this. IMAD is the image-space
// modifier played over the picture by ApplyImageSpaceModifier; its data lives in the DNAM subrecord, which the
// reference reads into TESImageSpaceModifier::Data as a raw 0xf4-byte block (Load 0x0052d510, Save 0x0052f250,
// ImageSpaceModifierEffectData::Endian 0x00531490). Reference class size is 0x730; the port stores the decoded data
// only and lets the compiler choose the class size.
//
// DNAM ("the DATA block"), exactly 0xf4 = 244 bytes, little-endian. Offsets below are from the DNAM start:
//   +0x000 u32   flags                         bit 0 = Animatable; the reference names the low byte m_bOverride
//   +0x004 f32   duration                      seconds; ResetFormData (0x0052bd40) default 1.0
//   +0x008 u32   parameter key counts [21][2]  multiply/add key counts. xEdit labels the first eight pairs HDR eye
//                                              adapt speed, bloom blur radius, bloom threshold, bloom scale, target
//                                              luminance min, target luminance max, sunlight scale and sky scale;
//                                              the next nine pairs are unknown (72 bytes); pairs 17-19 are cinematic
//                                              saturation, brightness and contrast; pair 20 is unknown (8 bytes).
//   +0x0b0 u32   tint colour key count         TNAM
//   +0x0b4 u32   blur radius key count         BNAM ("blurred screen")
//   +0x0b8 u32   double vision key count       VNAM
//   +0x0bc u32   radial blur strength keys     RNAM
//   +0x0c0 u32   radial blur ramp up keys      SNAM
//   +0x0c4 u32   radial blur start keys        UNAM
//   +0x0c8 u32   radial blur use target        flag (0x00000001 = Use Target)
//   +0x0cc f32   radial blur centre X
//   +0x0d0 f32   radial blur centre Y          ResetFormData default (0.5, 0.5)
//   +0x0d4 u32   depth of field strength keys  WNAM
//   +0x0d8 u32   depth of field distance keys  XNAM
//   +0x0dc u32   depth of field range keys     YNAM
//   +0x0e0 u8    depth of field use target     0x00000001 = Use Target
//   +0x0e1 u8    depth of field flags          bit 0 Mode - Front, bit 1 Mode - Back, bit 2 No Sky
//   +0x0e2 u8[2] unused
//   +0x0e4 u32   radial blur ramp down keys    NAM1
//   +0x0e8 u32   radial blur down start keys   NAM2
//   +0x0ec u32   fade colour key count         NAM3
//   +0x0f0 u32   motion blur strength keys     NAM4
//
// The actual key values are separate subrecords (BNAM/VNAM/TNAM/NAM3/RNAM/SNAM/UNAM/NAM1/NAM2/WNAM/XNAM/YNAM/NAM4
// and the per-channel IAD tags). They are key arrays consumed by NiFloatInterpolator/NiColorInterpolator, not by this
// data class, so the port keeps their counts from DNAM and drops the payloads. IMAD DNAM has no "noise" field.

// ResetFormData fills every count with 2 before Load runs, so a record without DNAM keeps those defaults.
inline constexpr std::array<std::array<std::uint32_t, 2>, 21> imad_default_parameter_key_counts() noexcept
{
    std::array<std::array<std::uint32_t, 2>, 21> counts{};
    for (auto& pair : counts)
        pair = {2, 2};
    return counts;
}

// Named channels inside ImadData::parameterKeyCounts. Gaps are the nine unknown HDR pairs and the final unknown pair.
enum ImadParameterChannel : std::size_t
{
    kImadHdrEyeAdaptSpeed = 0,
    kImadHdrBloomBlurRadius = 1,
    kImadHdrBloomThreshold = 2,
    kImadHdrBloomScale = 3,
    kImadHdrTargetLuminanceMin = 4,
    kImadHdrTargetLuminanceMax = 5,
    kImadHdrSunlightScale = 6,
    kImadHdrSkyScale = 7,
    kImadCinematicSaturation = 17,
    kImadCinematicBrightness = 18,
    kImadCinematicContrast = 19
};

// The decoded DNAM block. The member order and types match the reference bytes, so the struct is exactly 0xf4 bytes.
struct ImadData
{
    static constexpr std::size_t kSize = 0xf4;

    std::uint32_t flags = 0;                                // +0x000
    float duration = 1.0f;                                  // +0x004
    std::array<std::array<std::uint32_t, 2>, 21> parameterKeyCounts =
        imad_default_parameter_key_counts();                // +0x008
    std::uint32_t tintColorKeys = 2;                        // +0x0b0
    std::uint32_t blurRadiusKeys = 2;                       // +0x0b4
    std::uint32_t doubleVisionKeys = 2;                     // +0x0b8
    std::uint32_t radialBlurStrengthKeys = 2;               // +0x0bc
    std::uint32_t radialBlurRampUpKeys = 2;                 // +0x0c0
    std::uint32_t radialBlurStartKeys = 2;                  // +0x0c4
    std::uint32_t radialBlurUseTarget = 0;                  // +0x0c8
    float radialBlurCenterX = 0.5f;                         // +0x0cc
    float radialBlurCenterY = 0.5f;                         // +0x0d0
    std::uint32_t depthOfFieldStrengthKeys = 2;             // +0x0d4
    std::uint32_t depthOfFieldDistanceKeys = 2;             // +0x0d8
    std::uint32_t depthOfFieldRangeKeys = 2;                // +0x0dc
    std::uint8_t depthOfFieldUseTarget = 0;                 // +0x0e0
    std::uint8_t depthOfFieldFlags = 0;                     // +0x0e1
    std::array<std::uint8_t, 2> unused = {};                // +0x0e2
    std::uint32_t radialBlurRampDownKeys = 2;               // +0x0e4
    std::uint32_t radialBlurDownStartKeys = 2;              // +0x0e8
    std::uint32_t fadeColorKeys = 2;                        // +0x0ec
    std::uint32_t motionBlurStrengthKeys = 2;               // +0x0f0
};

static_assert(sizeof(ImadData) == ImadData::kSize, "IMAD DNAM must stay 0xf4 bytes");
static_assert(offsetof(ImadData, duration) == 0x004, "IMAD duration offset");
static_assert(offsetof(ImadData, parameterKeyCounts) == 0x008, "IMAD key-count matrix offset");
static_assert(offsetof(ImadData, tintColorKeys) == 0x0b0, "IMAD tint count offset");
static_assert(offsetof(ImadData, radialBlurUseTarget) == 0x0c8, "IMAD radial-blur flag offset");
static_assert(offsetof(ImadData, radialBlurCenterX) == 0x0cc, "IMAD radial-blur centre offset");
static_assert(offsetof(ImadData, depthOfFieldStrengthKeys) == 0x0d4, "IMAD DoF count offset");
static_assert(offsetof(ImadData, depthOfFieldUseTarget) == 0x0e0, "IMAD DoF target offset");
static_assert(offsetof(ImadData, depthOfFieldFlags) == 0x0e1, "IMAD DoF flags offset");
static_assert(offsetof(ImadData, radialBlurRampDownKeys) == 0x0e4, "IMAD ramp-down count offset");
static_assert(offsetof(ImadData, motionBlurStrengthKeys) == 0x0f0, "IMAD motion-blur count offset");

// What an IMAD record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is how the bulk path counts failures.
struct ImadFields
{
    std::string editorId;          // EDID
    std::string fullName;          // FULL
    ImadData data;                 // DNAM; ResetFormData's defaults until DNAM replaces them
    bool hasData = false;          // true once a DNAM subrecord was decoded
    FormId introSound = 0;         // RDSD
    FormId outroSound = 0;         // RDSI
    std::string error;
};

// Load's switch reads EDID, OBND, DNAM, the key-list arrays and RDSD/RDSI. The port decodes EDID, FULL, DNAM and the
// two sound links; OBND (TESForm bounds) and the key lists are dropped until their components exist. Unknown tags are
// ignored, as the reference default case ignores everything outside the IAD range. A DNAM shorter than 0xf4 or a sound
// id shorter than four bytes is an error rather than a default.
ImadFields decode_imad(const std::uint8_t* payload, std::size_t size);

class TESImageSpaceModifier : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 84;
    static constexpr std::size_t kDataSize = ImadData::kSize;

    TESImageSpaceModifier() noexcept { set_form_type(kFormType); }
    explicit TESImageSpaceModifier(ImadFields fields);
    ~TESImageSpaceModifier() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const ImadData& data() const noexcept { return data_; }
    bool has_data() const noexcept { return hasData_; }
    FormId intro_sound() const noexcept { return introSound_; }
    FormId outro_sound() const noexcept { return outroSound_; }

private:
    std::string editorId_;
    std::string fullName_;
    ImadData data_;
    bool hasData_ = false;
    FormId introSound_ = 0;
    FormId outroSound_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_imad_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 84 with the factory. Idempotent in effect: a second call is refused by register_form_constructor.
void register_imad_form();
