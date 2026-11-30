#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

// TESWaterForm (WATR, form type 78).
//
// Reference shape (include/TESWaterForm.h): TESForm + TESFullName + TESAttackDamageForm plus the water fields; the
// reference asserts 0x194 with Data at 0x84 and pWaterWeatherControl at 0x148. The port keeps the values other
// subsystems read - editor ID, bounds, full name, noise map, opacity, flags, material ID, the two sound/spell links,
// the 196-byte shader block and the three related water forms - and lets the compiler choose the size.
//
// TESWaterForm::Load is 0x0057ef80, ResetFormData 0x0057ef10, the constructor 0x0057eba0, InitItem 0x0057f8b0 and
// SaveWaterForm 0x0057fbf0. OBND reuses BoundVolume (TESBoundObject::LoadBoundData, 0x0050e810) exactly as ACTI/STAT.
//
// The record switch is:
//   EDID 0x44494445  editor ID
//   OBND 0x444e424f  bound volume (12 bytes)
//   FULL 0x4c4c5546  display name
//   DATA 0x41544144  the 196-byte visual block (older records could carry a 2-byte damage instead)
//   DNAM 0x4d414e44  the 196-byte visual block
//   NNAM 0x4d414e4e  noise texture path
//   ANAM 0x4d414e41  opacity, 1 byte (ResetFormData starts at 0x4b = 75)
//   FNAM 0x4d414e46  flags, 1 byte: bit 0 Causes Damage (IsDangerous, 0x00580060), bit 1 Reflective
//   SNAM 0x4d414e53  water sound, FormId (TESSound::pWaterSound)
//   XNAM 0x4d414e58  actor effect, FormId (SpellItem::pSpellItem; InitItem derives iRadiationDamage/iHealthRestoration
//                    from its effects)
//   MNAM 0x4d414e4d  material ID (BSStringT cMaterialID)
//   GNAM 0x4d414e47  three related water FormIds: daytime, nighttime, underwater
// Unknown tags are skipped, as the reference switch has no default case.
//
// The visual block is WaterShaderSettings: exactly 196 bytes (0xC4), laid out below. The FNV reference reads it with
// ReadTypedData(apFile, &Data, 196) (or GetChunkData(&Data, 196) for DNAM). A chunk shorter than 196 bytes cannot fill
// the block and is an error rather than a default. The DATA branch additionally resets the six trailing parameters
// after the read (UV scales 100/100/100, amplitude scales 1/0.5/0.25) and clears the attack damage; DNAM keeps the
// bytes verbatim. The 2-byte legacy "damage" DATA shape is not produced by FNV and is not accepted.
//
//   0x00 float  unknown
//   0x04 float  unknown
//   0x08 float  unknown (Initialize 0.5)
//   0x0c float  unknown (Initialize 1.0)
//   0x10 float  water properties - sun power              (Initialize 50.0)
//   0x14 float  water properties - reflectivity amount     (Initialize 0.5)
//   0x18 float  water properties - fresnel amount          (Initialize 0.025)
//   0x1c float  unused
//   0x20 float  fog above water - near plane               (Initialize 0.0)
//   0x24 float  fog above water - far plane                (Initialize 0.0)
//   0x28 u8[4]  shallow colour (R, G, B, A)                (Initialize 0, 128, 128, 0)
//   0x2c u8[4]  deep colour                                (Initialize 0, 0, 25, 0)
//   0x30 u8[4]  reflection colour                          (Initialize 255, 255, 255, 0)
//   0x34 u8     splatter mode + 3 padding bytes
//   0x38 float  rain simulator - force                     (Initialize 0.1)
//   0x3c float  rain simulator - velocity                  (Initialize 0.6)
//   0x40 float  rain simulator - falloff                   (Initialize 0.985)
//   0x44 float  rain simulator - dampner                   (Initialize 2.0)
//   0x48 float  displacement simulator - starting size     (Initialize 0.01)
//   0x4c float  displacement simulator - force             (Initialize 0.4)
//   0x50 float  displacement simulator - velocity          (Initialize 0.6)
//   0x54 float  displacement simulator - falloff           (Initialize 0.985)
//   0x58 float  displacement simulator - dampner           (Initialize 10.0)
//   0x5c float  rain simulator - starting size             (Initialize 0.05)
//   0x60 float  normals - noise scale                      (Initialize 1.0)
//   0x64 float  noise layer one - wind direction
//   0x68 float  noise layer two - wind direction
//   0x6c float  noise layer three - wind direction
//   0x70 float  noise layer one - wind speed
//   0x74 float  noise layer two - wind speed
//   0x78 float  noise layer three - wind speed
//   0x7c float  normals - depth falloff start              (Initialize 0.0)
//   0x80 float  normals - depth falloff end                (Initialize 0.0)
//   0x84 float  fog above water - amount                   (Initialize 1.0)
//   0x88 float  normals - UV scale                         (Initialize 500.0)
//   0x8c float  fog under water - amount                   (Initialize 1.0)
//   0x90 float  fog under water - near plane               (Initialize 0.0)
//   0x94 float  fog under water - far plane                (Initialize 1000.0)
//   0x98 float  water properties - distortion amount       (Initialize 250.0)
//   0x9c float  water properties - shininess               (Initialize 100.0)
//   0xa0 float  water properties - reflection HDR mult.    (Initialize 1.0)
//   0xa4 float  water properties - light radius            (Initialize 10000.0)
//   0xa8 float  water properties - light brightness        (Initialize 1.0)
//   0xac float  noise layer one - UV scale                 (Initialize 100.0)
//   0xb0 float  noise layer two - UV scale                 (Initialize 100.0)
//   0xb4 float  noise layer three - UV scale               (Initialize 100.0)
//   0xb8 float  noise layer one - amplitude scale          (Initialize 0.0)
//   0xbc float  noise layer two - amplitude scale          (Initialize 0.0)
//   0xc0 float  noise layer three - amplitude scale        (Initialize 0.0)
//
// The values in the last column are WaterShaderSettings::Initialize (0x0057e9c0), called from ResetFormData through
// Sky_GetStarsColor (0x0057eef0). The 196-byte block has no flags, water type or damage field: those are the FNAM,
// MNAM/GNAM and legacy-DATA/XNAM concepts above.

struct WaterColour
{
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::uint8_t alpha = 0;
};

// The 196-byte DATA/DNAM payload, in file order.
struct WaterData
{
    static constexpr std::size_t kWireSize = 196;

    float unknown0 = 0.1f;                        // 0x00
    float unknown1 = 90.0f;                       // 0x04
    float unknown2 = 0.5f;                        // 0x08
    float unknown3 = 1.0f;                        // 0x0c
    float sunPower = 50.0f;                       // 0x10
    float reflectivityAmount = 0.5f;              // 0x14
    float fresnelAmount = 0.025f;                 // 0x18
    float unused4 = 0.0f;                         // 0x1c
    float aboveWaterFogNear = 0.0f;               // 0x20
    float aboveWaterFogFar = 0.0f;                // 0x24
    WaterColour shallowColour{0, 128, 128, 0};    // 0x28
    WaterColour deepColour{0, 0, 25, 0};          // 0x2c
    WaterColour reflectionColour{255, 255, 255, 0}; // 0x30
    std::uint8_t splatterMode = 0;                // 0x34; three padding bytes follow
    float rainForce = 0.1f;                       // 0x38
    float rainVelocity = 0.6f;                    // 0x3c
    float rainFalloff = 0.985f;                   // 0x40
    float rainDampner = 2.0f;                     // 0x44
    float displacementStartingSize = 0.01f;       // 0x48
    float displacementForce = 0.4f;               // 0x4c
    float displacementVelocity = 0.6f;            // 0x50
    float displacementFalloff = 0.985f;           // 0x54
    float displacementDampner = 10.0f;            // 0x58
    float rainStartingSize = 0.05f;               // 0x5c
    float normalsNoiseScale = 1.0f;               // 0x60
    float layer1WindDirection = 0.0f;             // 0x64
    float layer2WindDirection = 0.0f;             // 0x68
    float layer3WindDirection = 0.0f;             // 0x6c
    float layer1WindSpeed = 0.0f;                 // 0x70
    float layer2WindSpeed = 0.0f;                 // 0x74
    float layer3WindSpeed = 0.0f;                 // 0x78
    float normalsDepthFalloffStart = 0.0f;        // 0x7c
    float normalsDepthFalloffEnd = 0.0f;          // 0x80
    float aboveWaterFogAmount = 1.0f;             // 0x84
    float normalsUvScale = 500.0f;                // 0x88
    float underwaterFogAmount = 1.0f;             // 0x8c
    float underwaterFogNear = 0.0f;               // 0x90
    float underwaterFogFar = 1000.0f;             // 0x94
    float distortionAmount = 250.0f;              // 0x98
    float shininess = 100.0f;                     // 0x9c
    float reflectionHdrMultiplier = 1.0f;         // 0xa0
    float lightRadius = 10000.0f;                 // 0xa4
    float lightBrightness = 1.0f;                 // 0xa8
    float layer1UvScale = 100.0f;                 // 0xac
    float layer2UvScale = 100.0f;                 // 0xb0
    float layer3UvScale = 100.0f;                 // 0xb4
    float layer1AmplitudeScale = 0.0f;            // 0xb8
    float layer2AmplitudeScale = 0.0f;            // 0xbc
    float layer3AmplitudeScale = 0.0f;            // 0xc0
};

// What a WATR record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct WaterFields
{
    std::string editorId;                         // EDID
    BoundVolume bounds;                           // OBND
    std::string fullName;                         // FULL
    std::string noiseMap;                         // NNAM
    std::uint8_t opacity = 0x4b;                  // ANAM; ResetFormData (0x0057ef10)
    std::uint8_t flags = 0;                       // FNAM; bit 0 Causes Damage, bit 1 Reflective
    std::string material;                         // MNAM; cMaterialID
    FormId sound = 0;                             // SNAM; pWaterSound
    FormId actorEffect = 0;                       // XNAM; pSpellItem
    WaterData data;                               // DATA/DNAM
    std::array<FormId, 3> relatedWaters{};        // GNAM; daytime, nighttime, underwater
    std::string error;
};

// TESWaterForm::Load (0x0057ef80). Unknown tags are ignored, as the reference switch has no default case. Fixed-size
// chunks shorter than their reader are errors rather than defaults.
WaterFields decode_water(const std::uint8_t* payload, std::size_t size);

class TESWaterForm : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 78;
    // DATA/DNAM's serialized size; the reference passes exactly this to ReadTypedData/GetChunkData.
    static constexpr std::size_t kDataSize = WaterData::kWireSize;

    TESWaterForm() noexcept { set_form_type(kFormType); }
    explicit TESWaterForm(WaterFields fields);
    ~TESWaterForm() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& noise_map() const noexcept { return noiseMap_; }
    std::uint8_t opacity() const noexcept { return opacity_; }
    // TESWaterForm::GetOpacity_00580100 is cAlpha / g_d100 (100.0).
    float opacity_ratio() const noexcept;
    std::uint8_t water_flags() const noexcept { return flags_; }
    const std::string& material() const noexcept { return material_; }
    FormId sound() const noexcept { return sound_; }
    FormId actor_effect() const noexcept { return actorEffect_; }
    const WaterData& data() const noexcept { return data_; }
    const std::array<FormId, 3>& related_waters() const noexcept { return relatedWaters_; }

    // IsDangerous (0x00580060) tests bit 0 of FNAM.
    bool causes_damage() const noexcept { return (flags_ & 0x01) != 0; }
    bool is_reflective() const noexcept { return (flags_ & 0x02) != 0; }
    bool is_dangerous() const noexcept { return causes_damage(); }

    // Constructor constants from 0x0057eba0. They are not record fields; they seed the noise generator.
    std::uint32_t noise_frequency_x() const noexcept { return noiseFrequencyX_; }
    std::uint32_t noise_frequency_y() const noexcept { return noiseFrequencyY_; }
    std::int32_t noise_octaves() const noexcept { return noiseOctaves_; }
    float noise_amplitude() const noexcept { return noiseAmplitude_; }
    float noise_lacunarity() const noexcept { return noiseLacunarity_; }
    float noise_bias() const noexcept { return noiseBias_; }
    float noise_gain() const noexcept { return noiseGain_; }

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string fullName_;
    std::string noiseMap_;
    std::uint8_t opacity_ = 0x4b;
    std::uint8_t flags_ = 0;
    std::string material_;
    FormId sound_ = 0;
    FormId actorEffect_ = 0;
    WaterData data_;
    std::array<FormId, 3> relatedWaters_{};
    std::uint32_t noiseFrequencyX_ = 9;
    std::uint32_t noiseFrequencyY_ = 9;
    std::int32_t noiseOctaves_ = 4;
    float noiseAmplitude_ = 0.5f;
    float noiseLacunarity_ = 2.0f;
    float noiseBias_ = 0.5f;
    float noiseGain_ = 0.5f;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_water_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 78 with the factory. Safe to call more than once.
void register_water_form();
