#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESEffectShader (EFSH, form type 79 / 0x4f, factory reference size 0x170).
//
// References: constructor 0x00505c40, ResetFormData 0x00505db0, InitItem 0x00505dd0, Load 0x00505e70,
// Save 0x005060f0, Copy 0x005062a0, Compare 0x005063d0, EffectShaderData::Initialize 0x00506510,
// EffectShaderData::Endian 0x00506850, TESTextureLoader::ReadTextureData 0x0048e3d0,
// CopySettingsTo 0x00507060 and CreateEffectData 0x00507830.
//
// The record switch of Load (0x00505e70), after the type-byte check for 0x4f:
//   EDID 0x44494445  editor ID (text; the reference alloca's the chunk and reads it as a C string)
//   OBND 0x444e424f  bound volume (12 bytes; TESForm::readOBNDSubRecord, no TESEffectShader member -> skipped)
//   ICON 0x4e4f4349  TextureShaderTexture (fill texture path)
//   ICO2 0x324f4349  ParticleShaderTexture (particle texture path)
//   NAM7 0x374d414e  BlockOutTexture (holes/block-out texture path)
//   DATA 0x41544144  the EffectShaderData block, 0x134 = 308 bytes
// There is no default case, so unknown tags are skipped. FNV EFSH has no DNAM, INAM, NAM0..NAM3, MODL or addon-model
// subrecord: the block tag is DATA, not DNAM, and the three texture tags are ICON/ICO2/NAM7. This was verified against
// the EFSH records in the installed FalloutNV.esm: every record's subrecord order is EDID, ICON, ICO2, NAM7, DATA and
// every DATA payload is exactly 308 bytes. The 0x1d8 / 472-byte effect-shader block belongs to a later record format
// and must not be used here.
//
// The addon-models link is not a separate tag. It is pAddonModels, the 32-bit FormID stored inside DATA at +0xf4; InitItem
// remaps it and resolves it to BGSDebris, and Save writes the FormID back into that word.
//
// DATA is modelled as a named-field struct rather than a byte image: every field after the leading cFlags byte is
// 4-byte aligned and 4 bytes wide, so the natural C++ layout matches the wire bytes exactly once the reference's
// 4-byte pAddonModels pointer is replaced by a 32-bit FormId. The reference reads most fields by name (CopySettingsTo,
// CreateEffectData, the alpha/UV animation code), so names plus offsetof assertions document the block better than
// ~70 byte-image accessors would. All bytes, including the three padding bytes after cFlags, are preserved.
//
// The fill texture and fill/edge/particle colours are part of this model because the reference reads them:
// CreateEffectData takes iFillColor and iEdgeColor through ShaderSource::Fill/Edge, CopySettingsTo reads
// iParticleColor1..3, the three alpha values and the three colour times, and iAlphaEdgeColor is used by the shader
// update path.
//
// EffectShaderData::Initialize (0x00506510) installs the defaults below. The constructor runs it, so a record without
// DATA keeps a fully initialized block. Load hands DATA to TESForm::ReadTypedData as sizeof(EffectShaderData); a short
// chunk copies only what is present and leaves the rest at those defaults. Like the other fixed-block port readers, this
// one rejects a short DATA instead, so a truncated record cannot silently mix wire bytes with constructor defaults.
// After the read, Load multiplies fParticleFull and fParticlePersistent by ParticleShader::GetShaderParticleCount() when
// they are in (0, 1]; that is a runtime adjustment, not a wire value, and is not applied here.

struct EfshData
{
    static constexpr std::size_t kSize = 0x134; // 308 bytes

    std::uint8_t flags = 0;                          // +0x00 cFlags
    std::array<std::uint8_t, 3> flagsPadding = {};   // +0x01 layoutPadding1

    std::int32_t textureBlendModeSource = 5;         // +0x04 eTextureBlendModeSource (D3DBLEND_SRCALPHA)
    std::int32_t textureBlendOperation = 1;          // +0x08 eTextureBlendOperation (D3DBLENDOP_ADD)
    std::int32_t textureZTestFunction = 3;           // +0x0c eTextureZTestFunction
    std::uint32_t fillColor = 0;                     // +0x10 iFillColor

    float fillAlphaFadeInTime = 0.0f;                // +0x14
    float fillAlphaFullTime = 0.0f;                  // +0x18
    float fillAlphaFadeOutTime = 0.0f;               // +0x1c
    float fillAlphaPersistentPercent = 0.0f;         // +0x20
    float fillAlphaPulseAmplitude = 0.0f;            // +0x24
    float fillAlphaPulseFrequency = 1.0f;            // +0x28
    float fillTextureUAnimSpeed = 0.0f;              // +0x2c
    float fillTextureVAnimSpeed = 0.0f;              // +0x30

    float edgeExponentValue = 1.0f;                  // +0x34
    std::uint32_t edgeColor = 0;                     // +0x38 iEdgeColor

    float edgeAlphaFadeInTime = 0.0f;                // +0x3c
    float edgeAlphaFullTime = 0.0f;                  // +0x40
    float edgeAlphaFadeOutTime = 0.0f;               // +0x44
    float edgeAlphaPersistentPercent = 0.0f;         // +0x48
    float edgeAlphaPulseAmplitude = 0.0f;            // +0x4c
    float edgeAlphaPulseFrequency = 1.0f;            // +0x50

    float fillAlphaFullPercent = 1.0f;               // +0x54
    float edgeAlphaFullPercent = 1.0f;               // +0x58
    std::int32_t textureBlendModeDest = 6;           // +0x5c eTextureBlendModeDest (D3DBLEND_INVSRCALPHA)

    std::int32_t particleBlendModeSource = 5;        // +0x60 eParticleBlendModeSource
    std::int32_t particleBlendOperation = 1;         // +0x64 eParticleBlendOperation
    std::int32_t particleZTestFunction = 4;          // +0x68 eParticleZTestFunction
    std::int32_t particleBlendModeDest = 6;          // +0x6c eParticleBlendModeDest

    float particleFadeInTime = 0.0f;                 // +0x70
    float particleFullTime = 0.0f;                   // +0x74
    float particleFadeOutTime = 0.0f;                // +0x78
    float particleFull = 1.0f;                       // +0x7c
    float particlePersistent = 1.0f;                 // +0x80
    float particleLifetime = 1.0f;                   // +0x84
    float particleLifeVar = 0.0f;                    // +0x88
    float particleNormalSpeed = 0.0f;                // +0x8c
    float particleNormalAcc = 0.0f;                  // +0x90

    std::array<float, 3> particleVelocity = {};      // +0x94 ParticleVelocity (x, y, z)
    std::array<float, 3> particleAcceleration = {};  // +0xa0 ParticleAcceleration (x, y, z)

    float particleScale1 = 1.0f;                     // +0xac
    float particleScale2 = 1.0f;                     // +0xb0
    float particleScale1Time = 0.0f;                 // +0xb4
    float particleScale2Time = 1.0f;                 // +0xb8

    std::uint32_t particleColor1 = 0x00ffffffu;      // +0xbc iParticleColor1
    std::uint32_t particleColor2 = 0x00ffffffu;      // +0xc0 iParticleColor2
    std::uint32_t particleColor3 = 0x00ffffffu;      // +0xc4 iParticleColor3
    float particleColor1Alpha = 1.0f;                // +0xc8
    float particleColor2Alpha = 1.0f;                // +0xcc
    float particleColor3Alpha = 1.0f;                // +0xd0
    float particleColor1Time = 0.0f;                 // +0xd4
    float particleColor2Time = 0.5f;                 // +0xd8
    float particleColor3Time = 1.0f;                 // +0xdc

    float particleNormalSpeedVar = 0.0f;             // +0xe0
    float particleRotate = 0.0f;                     // +0xe4
    float particleRotateVar = 0.0f;                  // +0xe8
    float particleRotateSpeed = 0.0f;                // +0xec
    float particleRotateSpeedVar = 0.0f;             // +0xf0

    // Disk width is 4 bytes. The reference's field is BGSDebris*; the port keeps the serialized FormID.
    FormId addonModels = 0;                          // +0xf4 pAddonModels

    float alphaTestStartTime = 0.0f;                 // +0xf8
    float alphaTestEndTime = 10.0f;                  // +0xfc
    float alphaTestStartValue = 255.0f;              // +0x100
    float alphaTestEndValue = 0.0f;                  // +0x104
    float alphaEdgeWidth = 0.0f;                     // +0x108
    std::uint32_t alphaEdgeColor = 0x00ffffffu;      // +0x10c iAlphaEdgeColor
    float explosionSpeed = 0.0f;                     // +0x110

    std::uint32_t particleTextureCountX = 1;         // +0x114 iParticleTextureCountX
    std::uint32_t particleTextureCountY = 1;         // +0x118 iParticleTextureCountY

    float addOnFadeInTime = 1.0f;                    // +0x11c
    float addOnFadeOutTime = 1.0f;                   // +0x120
    float addOnScaleStart = 1.0f;                    // +0x124
    float addOnScaleEnd = 1.0f;                      // +0x128
    float addOnScaleInTime = 1.0f;                   // +0x12c
    float addOnScaleOutTime = 1.0f;                  // +0x130
};

static_assert(sizeof(EfshData) == EfshData::kSize, "EFSH DATA must stay 0x134 bytes");
static_assert(offsetof(EfshData, flags) == 0x00, "EFSH flags offset");
static_assert(offsetof(EfshData, textureBlendModeSource) == 0x04, "EFSH texture blend source offset");
static_assert(offsetof(EfshData, fillColor) == 0x10, "EFSH fill colour offset");
static_assert(offsetof(EfshData, edgeColor) == 0x38, "EFSH edge colour offset");
static_assert(offsetof(EfshData, textureBlendModeDest) == 0x5c, "EFSH texture blend dest offset");
static_assert(offsetof(EfshData, particleBlendModeDest) == 0x6c, "EFSH particle blend dest offset");
static_assert(offsetof(EfshData, particleVelocity) == 0x94, "EFSH particle velocity offset");
static_assert(offsetof(EfshData, particleColor1) == 0xbc, "EFSH particle colour 1 offset");
static_assert(offsetof(EfshData, addonModels) == 0xf4, "EFSH addon FormID offset");
static_assert(offsetof(EfshData, particleTextureCountY) == 0x118, "EFSH particle texture count offset");
static_assert(offsetof(EfshData, addOnScaleOutTime) == 0x130, "EFSH addon scale-out time offset");

// What an EFSH record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is how the bulk path counts failures.
struct EffectShaderFields
{
    std::string editorId;            // EDID
    std::string textureShaderTexture;  // ICON; the reference's TextureShaderTexture / fill texture
    std::string particleShaderTexture; // ICO2; ParticleShaderTexture
    std::string blockOutTexture;       // NAM7; BlockOutTexture
    EfshData data;                     // DATA; constructor defaults until DATA replaces the block
    std::string error;
};

// Decodes EDID, ICON, ICO2, NAM7 and DATA. Unknown tags are ignored, as the reference switch has no default case.
// OBND belongs to TESForm and has no TESEffectShader member, so it is skipped. A DATA block shorter than 0x134 is an
// error rather than a default.
EffectShaderFields decode_effect_shader(const std::uint8_t* payload, std::size_t size);

class TESEffectShader : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 79;
    static constexpr std::size_t kDataSize = EfshData::kSize;

    TESEffectShader() noexcept { set_form_type(kFormType); }
    explicit TESEffectShader(EffectShaderFields fields);
    ~TESEffectShader() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& texture_shader_texture() const noexcept { return textureShaderTexture_; }
    const std::string& particle_shader_texture() const noexcept { return particleShaderTexture_; }
    const std::string& block_out_texture() const noexcept { return blockOutTexture_; }
    const EfshData& data() const noexcept { return data_; }
    FormId addon_models() const noexcept { return data_.addonModels; }

private:
    std::string editorId_;
    std::string textureShaderTexture_;
    std::string particleShaderTexture_;
    std::string blockOutTexture_;
    EfshData data_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_effect_shader_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 79 with the factory. A second call is refused by register_form_constructor.
void register_effect_shader_form();
