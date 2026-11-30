#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI/TREE

// TESGrass (form type 36, 0x24).
//
// Reference shape: TESBoundObject + TESModel plus the 32-byte GRASS_DATA block at +0x48; the reference asserts 0x68.
// The port keeps what a grass placement consumer reads - the editor id, the .nif model path, the bound volume and the
// GRASS_DATA block - and lets the compiler choose the size.
//
// TESGrass::LoadForm is 0x00509f80, ResetFormData 0x00509ee0 and InitItem 0x00509f50. OBND reuses BoundVolume, whose
// radius is BoundVolume::radius (TESBoundObject::GetBoundSize, 0x0050ebf0).

// TESGrass__GRASS_WATER_STATE (include/TESGrass__GRASS_DATA.h). The field is a 32-bit word in the record, so the enum
// is fixed-width rather than a byte enum.
enum class GrassWaterState : std::uint32_t
{
    AboveOnlyAtLeast = 0,
    AboveOnlyAtMost = 1,
    BelowOnlyAtLeast = 2,
    BelowOnlyAtMost = 3,
    BothAtLeast = 4,
    BothAtMost = 5,
    BothAtMostAbove = 6,
    BothAtMostBelow = 7,
};

inline constexpr std::uint32_t kGrassWaterStateCount = 8;

// GRASS_DATA, the 32-byte DATA block. Offsets are the reference's (TESGrass__GRASS_DATA.h):
//
//   +0x00 u8   density           m_ucDensity
//   +0x01 u8   minSlope          m_ucMinSlope, degrees
//   +0x02 u8   maxSlope          m_ucMaxSlope, degrees
//   +0x03 u8   unknown3          layout padding
//   +0x04 u16  unitsFromSurface  m_usUnitsFromSurface, water distance
//   +0x06 u16  unknown6          layout padding
//   +0x08 u32  waterState        m_eWaterState (GrassWaterState)
//   +0x0c f32  positionRange     m_fPositionRange
//   +0x10 f32  heightRange       m_fHeightRange
//   +0x14 f32  wavePeriod        m_fWavePeriod
//   +0x18 f32  waveAmplitude     m_fWavePhase in the reference; the value that varies the wave
//   +0x1c u8   flags             cFlags (bit 0 underwater, bit 1 unknown, bit 2 fit to slope)
//   +0x1d u8[3] unknown1D        layout padding
//
// The defaults are the ones ResetFormData (0x00509ee0) writes: 30, 0, 90, 0, GWS_ABOVE_ONLY_ATLEAST, 32.0, 0.2, 0.5,
// 10.0 and no flags.
struct GrassData
{
    std::uint8_t density = 30;                                           // +0x00
    std::uint8_t minSlope = 0;                                           // +0x01
    std::uint8_t maxSlope = 90;                                          // +0x02
    std::uint8_t unknown3 = 0;                                           // +0x03
    std::uint16_t unitsFromSurface = 0;                                  // +0x04
    std::uint16_t unknown6 = 0;                                          // +0x06
    GrassWaterState waterState = GrassWaterState::AboveOnlyAtLeast;       // +0x08
    float positionRange = 32.0f;                                         // +0x0c
    float heightRange = 0.2f;                                            // +0x10
    float wavePeriod = 0.5f;                                             // +0x14
    float waveAmplitude = 10.0f;                                         // +0x18
    std::uint8_t flags = 0;                                              // +0x1c
    std::uint8_t unknown1D[3] = {0, 0, 0};                               // +0x1d
};

static_assert(sizeof(GrassWaterState) == 4, "the water state is a 32-bit record field");
static_assert(sizeof(GrassData) == 32, "GrassData is the 32-byte DATA chunk");
static_assert(offsetof(GrassData, density) == 0x00, "GRASS_DATA density offset");
static_assert(offsetof(GrassData, minSlope) == 0x01, "GRASS_DATA min slope offset");
static_assert(offsetof(GrassData, maxSlope) == 0x02, "GRASS_DATA max slope offset");
static_assert(offsetof(GrassData, unitsFromSurface) == 0x04, "GRASS_DATA water distance offset");
static_assert(offsetof(GrassData, waterState) == 0x08, "GRASS_DATA water state offset");
static_assert(offsetof(GrassData, positionRange) == 0x0c, "GRASS_DATA position range offset");
static_assert(offsetof(GrassData, heightRange) == 0x10, "GRASS_DATA height range offset");
static_assert(offsetof(GrassData, wavePeriod) == 0x14, "GRASS_DATA wave period offset");
static_assert(offsetof(GrassData, waveAmplitude) == 0x18, "GRASS_DATA wave amplitude offset");
static_assert(offsetof(GrassData, flags) == 0x1c, "GRASS_DATA flags offset");

// What a GRAS record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct GrassFields
{
    std::string editorId;      // EDID
    std::string model;         // MODL; TESModel path, not the MODT texture list
    BoundVolume bounds;        // OBND
    GrassData data;            // DATA; defaults survive when the chunk is absent
    std::string error;
};

// LoadForm's switch: EDID, OBND, MODL/MODT and DATA. MODL is the path; MODT is the model texture list and is skipped
// rather than read as a string. Unknown tags are ignored, as the reference switch has no default case. A fixed-size
// chunk shorter than its reader is an error rather than a default.
GrassFields decode_grass(const std::uint8_t* payload, std::size_t size);

class TESGrass : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 36;
    TESGrass() noexcept { set_form_type(kFormType); }
    explicit TESGrass(GrassFields fields);
    ~TESGrass() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const GrassData& data() const noexcept { return data_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    GrassData data_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_grass_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 36 with the factory. Safe to call more than once; a duplicate registration is refused.
void register_grass_form();
