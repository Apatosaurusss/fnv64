#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESImageSpace (form type 83, record tag IMGS).
//
// This is the *image space* record, not the image-space modifier: IMAD (type 84) is TESImageSpaceModifier and holds
// interpolator key counts; IMGS holds the actual parameter values that ImageSpaceManager copies into its current
// parameter block. Reference class size is 0xb0: TESForm plus one 0x98-byte ImageSpaceModifierParameterData at +0x18.
// The port stores the decoded block only and lets the compiler choose the class size.
//
// TESImageSpace::Load is 0x0052b440 (form type byte 0x53 = 83), ResetFormData 0x0052b410, Save 0x0052b630.
// Load reads EDID, OBND and DNAM. OBND goes through TESForm::readOBNDSubRecord and TESImageSpace owns no bounds
// members, so the port skips it, like the other unmodelled tags: the switch has no default case and unknown tags are
// ignored.
//
// DNAM is exactly 0x98 = 152 bytes, little-endian. It is the whole ImageSpaceModifierParameterData struct; Load passes
// sizeof(data) to GetChunkData and Save appends the same 0x98 bytes. Offsets are from the DNAM start:
//
//   HDR (15 floats, 0x00-0x3b)
//     +0x00 f32 eye adapt speed
//     +0x04 f32 blur radius
//     +0x08 f32 blur passes
//     +0x0c f32 emissive mult
//     +0x10 f32 target luminance
//     +0x14 f32 upper luminance clamp
//     +0x18 f32 bright scale
//     +0x1c f32 bright clamp
//     +0x20 f32 luminance ramp no tex
//     +0x24 f32 luminance ramp min
//     +0x28 f32 luminance ramp max
//     +0x2c f32 sunlight dimmer
//     +0x30 f32 grass dimmer
//     +0x34 f32 tree dimmer
//     +0x38 f32 skin dimmer
//   Bloom (3 floats, 0x3c-0x47)
//     +0x3c f32 blur radius
//     +0x40 f32 alpha mult interior
//     +0x44 f32 alpha mult exterior
//   Get Hit (3 floats, 0x48-0x53)
//     +0x48 f32 blur radius
//     +0x4c f32 blur damping constant
//     +0x50 f32 damping constant
//   Night Eye (4 floats, 0x54-0x63)
//     +0x54 f32 tint red
//     +0x58 f32 tint green
//     +0x5c f32 tint blue
//     +0x60 f32 brightness
//   Cinematic (8 floats, 0x64-0x83)
//     +0x64 f32 saturation
//     +0x68 f32 contrast average luminance
//     +0x6c f32 contrast value
//     +0x70 f32 brightness
//     +0x74 f32 tint red
//     +0x78 f32 tint green
//     +0x7c f32 tint blue
//     +0x80 f32 tint value
//   +0x84 u32   unused (4 words, 16 bytes)
//   +0x94 u8    flags: bit 0 saturation, bit 1 contrast, bit 2 tint, bit 3 brightness
//   +0x95 u8[3] unused
//
// Every byte in the block is kept. There is no depth-of-field, radial-blur, double-vision, fade or motion-blur field in
// IMGS DNAM: those values enter through IMAD's key-count matrix and interpolator streams. (xEdit labels the whole block
// HDR/Bloom/Get Hit/Night Eye/Cinematic exactly as above; the reference only names the five arrays.)
//
// Reference grouping, which the flat member list below reproduces byte for byte:
//   m_afFirstParameterSet[15]         = HDR
//   m_afSecondParameterSet[3]         = Bloom
//   m_afThirdParameterSet[3]          = Get Hit
//   m_afFourthParameterSet[4]         = Night Eye
//   m_afColorAndAlphaParameters[12]   = Cinematic (8) followed by the four unused words
//   ShaderConstantData (u32 at 0x94)  = flags byte plus three unused bytes
//
// ImageSpaceModifierParameterData::Endian (0x00b8ad00) swaps the first, second, third and color/alpha arrays and the
// trailing word, but forgets m_afFourthParameterSet (the four Night Eye floats). The port always decodes little-endian,
// so that reference-only quirk changes no value here; it is noted so nobody "fixes" the offsets later.
//
// ResetFormData memsets Data, so a record without DNAM has an all-zero block. The 0.5/7.0/2.25 defaults that
// ImageSpaceManager::InitDefaultImagespaceValues installs belong to the manager's fallback block, not to a form.

// Flag bits at DNAM +0x94 (xEdit's Flags byte).
enum ImgsDataFlag : std::uint8_t
{
    kImgsFlagSaturation = 0x01,
    kImgsFlagContrast = 0x02,
    kImgsFlagTint = 0x04,
    kImgsFlagBrightness = 0x08
};

// The decoded DNAM block. Member order and types match the reference bytes, so the struct is exactly 0x98 bytes.
struct ImgsData
{
    static constexpr std::size_t kSize = 0x98;

    // HDR parameter set.
    float eyeAdaptSpeed = 0.0f;              // +0x00
    float blurRadius = 0.0f;                 // +0x04
    float blurPasses = 0.0f;                 // +0x08
    float emissiveMult = 0.0f;               // +0x0c
    float targetLuminance = 0.0f;            // +0x10
    float upperLuminanceClamp = 0.0f;        // +0x14
    float brightScale = 0.0f;                // +0x18
    float brightClamp = 0.0f;                // +0x1c
    float luminanceRampNoTex = 0.0f;         // +0x20
    float luminanceRampMin = 0.0f;           // +0x24
    float luminanceRampMax = 0.0f;           // +0x28
    float sunlightDimmer = 0.0f;             // +0x2c
    float grassDimmer = 0.0f;                // +0x30
    float treeDimmer = 0.0f;                 // +0x34
    float skinDimmer = 0.0f;                 // +0x38

    // Bloom parameter set.
    float bloomBlurRadius = 0.0f;            // +0x3c
    float bloomAlphaMultInterior = 0.0f;     // +0x40
    float bloomAlphaMultExterior = 0.0f;     // +0x44

    // Get Hit parameter set.
    float getHitBlurRadius = 0.0f;           // +0x48
    float getHitBlurDampingConstant = 0.0f;  // +0x4c
    float getHitDampingConstant = 0.0f;      // +0x50

    // Night Eye parameter set (the reference's m_afFourthParameterSet).
    float nightEyeTintRed = 0.0f;            // +0x54
    float nightEyeTintGreen = 0.0f;          // +0x58
    float nightEyeTintBlue = 0.0f;           // +0x5c
    float nightEyeBrightness = 0.0f;         // +0x60

    // Cinematic block, first eight entries of m_afColorAndAlphaParameters.
    float cinematicSaturation = 0.0f;        // +0x64
    float cinematicContrastAverageLuminance = 0.0f; // +0x68
    float cinematicContrast = 0.0f;          // +0x6c
    float cinematicBrightness = 0.0f;        // +0x70
    float cinematicTintRed = 0.0f;           // +0x74
    float cinematicTintGreen = 0.0f;         // +0x78
    float cinematicTintBlue = 0.0f;          // +0x7c
    float cinematicTintValue = 0.0f;         // +0x80

    // Four ignored words, then the flags byte and three ignored bytes (the reference's ShaderConstantData word).
    std::array<std::uint32_t, 4> unused = {}; // +0x84
    std::uint8_t flags = 0;                   // +0x94
    std::array<std::uint8_t, 3> unusedTail = {}; // +0x95
};

static_assert(sizeof(ImgsData) == ImgsData::kSize, "IMGS DNAM must stay 0x98 bytes");
static_assert(offsetof(ImgsData, eyeAdaptSpeed) == 0x00, "IMGS HDR start offset");
static_assert(offsetof(ImgsData, skinDimmer) == 0x38, "IMGS HDR end offset");
static_assert(offsetof(ImgsData, bloomBlurRadius) == 0x3c, "IMGS bloom offset");
static_assert(offsetof(ImgsData, getHitBlurRadius) == 0x48, "IMGS get-hit offset");
static_assert(offsetof(ImgsData, nightEyeTintRed) == 0x54, "IMGS night-eye offset");
static_assert(offsetof(ImgsData, cinematicSaturation) == 0x64, "IMGS cinematic offset");
static_assert(offsetof(ImgsData, cinematicTintValue) == 0x80, "IMGS cinematic tint-value offset");
static_assert(offsetof(ImgsData, unused) == 0x84, "IMGS unused words offset");
static_assert(offsetof(ImgsData, flags) == 0x94, "IMGS flags offset");
static_assert(offsetof(ImgsData, unusedTail) == 0x95, "IMGS trailing bytes offset");

// What an IMGS record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is how the bulk path counts failures.
struct ImageSpaceFields
{
    std::string editorId;   // EDID
    ImgsData data;          // DNAM; ResetFormData's zero block until DNAM replaces it
    std::string error;
};

// EDID and DNAM. Unknown tags are ignored, as the reference switch has no default case. OBND belongs to TESForm and
// has no TESImageSpace member, so it is skipped. A DNAM shorter than 0x98 is an error rather than a default.
//
// Note: the reference has a legacy path for chunks smaller than 0x98 (it copies 0x38 bytes, forces
// m_afFirstParameterSet[14] = 1.0, then moves the remaining 0x5c bytes from source +0x38 to destination +0x3c, which
// upgrades a pre-0x98 0x94-byte block). The port rejects all short blocks so a truncated record cannot be misread as a
// valid old one; the policy matches the other fixed-block data classes.
ImageSpaceFields decode_image_space(const std::uint8_t* payload, std::size_t size);

class TESImageSpace : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 83;
    static constexpr std::size_t kDataSize = ImgsData::kSize;

    TESImageSpace() noexcept { set_form_type(kFormType); }
    explicit TESImageSpace(ImageSpaceFields fields);
    ~TESImageSpace() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const ImgsData& data() const noexcept { return data_; }

private:
    std::string editorId_;
    ImgsData data_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_image_space_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 83 with the factory. Idempotent in effect: a second call is refused by register_form_constructor.
void register_image_space_form();
