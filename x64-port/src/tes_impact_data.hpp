#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

class FormRegistry;

// BGSImpactData (IPCT, form type 94), the impact-effect description referenced by weapons, projectiles and explosions.
//
// Reference shape: TESForm, TESModel, BGSImpactData__IMPACT_DATA_DATA Data, BGSTextureSet* pDecalTextureSet,
// TESSound* pSound1, TESSound* pSound2 and DecalData DData; the reference asserts 0x78. Layout there: Data +0x30,
// pDecalTextureSet +0x48, pSound1 +0x4c, pSound2 +0x50 and DData +0x54. The port keeps the decoded values and lets the
// compiler choose the class size.
//
// Entry points: BGSImpactData::BGSImpactData 0x0058db40, ResetFormData 0x0058dc90, Load/LoadForm 0x0058dea0,
// InitItem 0x0058e560 and Save 0x0058e450. DecalData::DecalData is 0x00593240 and DecalData::Load 0x00593450.
// OBND reuses BoundVolume (TESBoundObject::LoadBoundData, 0x0050e810, reads 12 bytes).
//
// Load's switch, with the exact tags and reader sizes:
//   EDID  C string                       SetEditorID_AtRuntime reads up to 0x200 bytes
//   OBND  12 bytes                       readOBNDSubRecord, two ShortPoint3 corners
//   MODL  C string                       TESModel::LoadModelData; MODT is the model texture list, not a path
//   DATA  0x18 bytes (form version >=10) BGSImpactData__IMPACT_DATA_DATA, read with ReadTypedData
//         0x38 bytes (form version <10)  BGSImpactData__OLD_IMPACT_DATA_DATA, copied field by field
//   DODT  0x24 bytes                     DecalData::Load, the impact decal result
//   DNAM  4 bytes                        BGSTextureSet FormID (pDecalTextureSet)
//   SNAM  4 bytes                        TESSound FormID (pSound1, the impact sound)
//   NAM1  4 bytes                        TESSound FormID (pSound2, the secondary sound)
//
// There is no FULL: BGSImpactData has no TESFullName component. The decal shape is DODT (DecalData); DNAM is only the
// texture-set link, and InitItem copies that set's DecalData over DData when DATA flag bit 0 is set.
//
// ResetFormData (0x0058dc90) zeroes Data and keeps these defaults: effect duration 0.25, orientation ORIENT_PROJ_REFLECT
// (2), angle threshold 15.0, placement radius 16.0, sound level NORMAL (1); the three links are null. The port also
// starts from the DecalData constructor's defaults, since the reference constructs DData before Load runs.

// ORIENTATION values stored in DATA +0x04 (enum BGSImpactData__ORIENTATION).
enum ImpactOrientation : std::uint32_t
{
    kImpactOrientSurfaceNormal = 0,   // ORIENT_SURFACE_NORMAL
    kImpactOrientProjVector = 1,      // ORIENT_PROJ_VECTOR
    kImpactOrientProjReflect = 2,     // ORIENT_PROJ_REFLECT; ResetFormData default
    kImpactOrientCount = 3            // ORIENT_COUNT
};

// DATA.cFlags bit 0 (BGSImpactData::IsFlagSet, 0x0058de80): when set, InitItem copies decal data from the texture set
// (or defaults if it is missing), Save omits DODT and Compare ignores the cached decal block.
inline constexpr std::uint8_t kImpactFlagUseTextureSetDecalData = 0x01;

// The current DATA block, form version >= 10: 0x18 bytes. ReadTypedData copies it whole, so the padding bytes exist in
// the reference and every field below is at its reference offset.
struct ImpactData
{
    static constexpr std::size_t kSize = 0x18;

    float effectDuration = 0.25f;              // +0x00; seconds
    std::uint32_t orientation = kImpactOrientProjReflect;   // +0x04
    float angleThreshold = 15.0f;              // +0x08; degrees
    float placementRadius = 16.0f;             // +0x0c
    std::uint32_t soundLevel = 1;              // +0x10; SOUND_LEVEL: LOUD 0, NORMAL 1, SILENT 2
    std::uint8_t flags = 0;                    // +0x14; bit 0 = kImpactFlagUseTextureSetDecalData
    std::array<std::uint8_t, 3> padding = {};  // +0x15
};

static_assert(sizeof(ImpactData) == ImpactData::kSize, "IPCT DATA must stay 0x18 bytes");
static_assert(offsetof(ImpactData, effectDuration) == 0x00, "IPCT effect duration offset");
static_assert(offsetof(ImpactData, orientation) == 0x04, "IPCT orientation offset");
static_assert(offsetof(ImpactData, angleThreshold) == 0x08, "IPCT angle threshold offset");
static_assert(offsetof(ImpactData, placementRadius) == 0x0c, "IPCT placement radius offset");
static_assert(offsetof(ImpactData, soundLevel) == 0x10, "IPCT sound level offset");
static_assert(offsetof(ImpactData, flags) == 0x14, "IPCT flags offset");

// The legacy DATA block, form version < 10: 0x38 bytes. Load zeroes Data, copies five scalars into it and copies the
// decal fields into DData; the fields below carry the reference names and offsets.
struct ImpactOldData
{
    static constexpr std::size_t kSize = 0x38;

    float decalMinWidth = 8.0f;                // +0x00
    float effectDuration = 0.25f;              // +0x04
    float parallaxScale = 1.0f;                // +0x08
    std::uint32_t orientation = kImpactOrientProjReflect;   // +0x0c
    std::uint8_t flags = 0;                    // +0x10; cFlags
    std::uint8_t parallaxPasses = 4;           // +0x11
    std::array<std::uint8_t, 2> padding = {};  // +0x12
    float decalMaxWidth = 32.0f;               // +0x14
    float projectionDepth = 32.0f;             // +0x18
    float decalMinHeight = 8.0f;               // +0x1c
    float decalMaxHeight = 32.0f;              // +0x20
    float shininess = 4.0f;                    // +0x24
    float angleThreshold = 15.0f;              // +0x28
    float placementRadius = 16.0f;             // +0x2c
    std::uint32_t color = 0xffffffffu;         // +0x30; iColor
    std::uint32_t soundLevel = 1;              // +0x34
};

static_assert(sizeof(ImpactOldData) == ImpactOldData::kSize, "IPCT legacy DATA must stay 0x38 bytes");
static_assert(offsetof(ImpactOldData, effectDuration) == 0x04, "IPCT legacy duration offset");
static_assert(offsetof(ImpactOldData, orientation) == 0x0c, "IPCT legacy orientation offset");
static_assert(offsetof(ImpactOldData, flags) == 0x10, "IPCT legacy flags offset");
static_assert(offsetof(ImpactOldData, angleThreshold) == 0x28, "IPCT legacy angle offset");
static_assert(offsetof(ImpactOldData, soundLevel) == 0x34, "IPCT legacy sound level offset");

// DecalData (DODT), 0x24 bytes packed. DecalData::Load reads exactly sizeof(DataRecordView) = 0x24 bytes. The
// constructor sets every field below except flags and the two padding bytes; the port starts those at zero.
struct ImpactDecalData
{
    static constexpr std::size_t kSize = 0x24;

    float decalMinWidth = 8.0f;                // +0x00
    float decalMaxWidth = 32.0f;               // +0x04
    float decalMinHeight = 8.0f;               // +0x08
    float decalMaxHeight = 32.0f;              // +0x0c
    float projectionDepth = 32.0f;             // +0x10
    float shininess = 4.0f;                    // +0x14
    float parallaxScale = 1.0f;                // +0x18
    std::uint8_t parallaxPasses = 4;           // +0x1c
    std::uint8_t flags = 0;                    // +0x1d
    std::array<std::uint8_t, 2> padding = {};  // +0x1e
    std::uint32_t color = 0xffffffffu;         // +0x20; iColor, ARGB
};

static_assert(sizeof(ImpactDecalData) == ImpactDecalData::kSize, "IPCT DODT must stay 0x24 bytes");
static_assert(offsetof(ImpactDecalData, decalMaxWidth) == 0x04, "IPCT decal max width offset");
static_assert(offsetof(ImpactDecalData, projectionDepth) == 0x10, "IPCT decal projection depth offset");
static_assert(offsetof(ImpactDecalData, parallaxPasses) == 0x1c, "IPCT decal parallax passes offset");
static_assert(offsetof(ImpactDecalData, color) == 0x20, "IPCT decal color offset");

// What an IPCT record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is how the bulk path counts failures.
struct ImpactFields
{
    std::string editorId;                 // EDID
    std::string model;                    // MODL only; MODT is model data, not a path
    BoundVolume bounds;                   // OBND
    ImpactData data;                      // DATA 0x18; ResetFormData defaults until DATA replaces them
    ImpactDecalData decal;                // DODT 0x24; DecalData constructor defaults until DODT replaces them
    FormId decalTextureSet = 0;           // DNAM
    FormId impactSound = 0;               // SNAM; pSound1
    FormId secondarySound = 0;            // NAM1; pSound2
    bool hasData = false;                 // true once a DATA subrecord was decoded
    bool hasDecal = false;                // true once DODT, or the legacy DATA block's decal fields, were decoded
    std::string error;
};

// Load's switch: EDID, OBND, MODL, DATA, DODT, DNAM, SNAM and NAM1. Unknown tags are ignored, as the reference switch
// has no default case. Missing optional tags keep the ResetFormData and DecalData defaults. A fixed-size chunk shorter
// than its reader is an error rather than a default.
//
// The port has no record version, so the DATA chunk length selects the layout the way the ARMA port selects BMDT:
// exactly 0x38 bytes is the legacy block (form version < 10), anything else needs at least 0x18 bytes and is read as the
// current block. A legacy block also fills the decal fields, matching the reference's copy into DData.
ImpactFields decode_impact(const std::uint8_t* payload, std::size_t size);

struct ImpactInitResult
{
    bool missingTextureSet = false;
    bool missingImpactSound = false;
    bool missingSecondarySound = false;
    bool copiedTextureSetDecal = false;
    bool usedDefaultDecal = false;
    bool alreadyInitialized = false;
    std::string error;
};

class BGSImpactData : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 94;
    static constexpr std::size_t kDataSize = ImpactData::kSize;
    static constexpr std::size_t kOldDataSize = ImpactOldData::kSize;
    static constexpr std::size_t kDecalSize = ImpactDecalData::kSize;

    BGSImpactData() noexcept { set_form_type(kFormType); }
    explicit BGSImpactData(ImpactFields fields);
    ~BGSImpactData() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const ImpactData& data() const noexcept { return data_; }
    const ImpactDecalData& decal() const noexcept { return decal_; }
    FormId decal_texture_set() const noexcept { return decalTextureSet_; }
    FormId impact_sound() const noexcept { return impactSound_; }
    FormId secondary_sound() const noexcept { return secondarySound_; }
    bool has_data() const noexcept { return hasData_; }
    bool has_decal() const noexcept { return hasDecal_; }
    // InitItem fixups keep stable FormIDs and resolve typed objects through the x64 registry.
    ImpactInitResult init_item(FormRegistry& registry);

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    ImpactData data_;
    ImpactDecalData decal_;
    FormId decalTextureSet_ = 0;
    FormId impactSound_ = 0;
    FormId secondarySound_ = 0;
    bool hasData_ = false;
    bool hasDecal_ = false;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_impact_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 94 with the factory. Idempotent in effect: a second call is refused by register_form_constructor.
void register_impact_form();
