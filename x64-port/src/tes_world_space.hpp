#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>

#include "form_base.hpp"

// TESWorldSpace (form type 65, 0x41).
//
// Reference shape: TESForm + TESFullName + TESTexture, 0xec bytes. TESWorldSpace::Load is 0x00583560, the constructor
// 0x00582c20 and InitializeData 0x00583070. This port is data-only: the cell map, terrain manager, portal graph and
// persistent-reference lists are Gamebryo/kernel state and are not carried until their consumers exist. What is kept
// is everything the record itself stores, so a worldspace can be decoded and inspected without constructing a form.
//
// Load's switch has no default case, so unknown tags are skipped. Fixed-size chunks shorter than their reader are
// errors rather than defaults.

// MNAM, 16 bytes: two 32-bit usable dimensions followed by the NW and SE map cells. The record stores the cells as
// four int16, not as floats.
struct WorldSpaceMapCell
{
    std::int16_t x = 0;
    std::int16_t y = 0;
};

struct WorldSpaceMapData
{
    std::int32_t useableX = 0;    // +0x00
    std::int32_t useableY = 0;    // +0x04
    WorldSpaceMapCell northWest;  // +0x08
    WorldSpaceMapCell southEast;  // +0x0c
};

static_assert(sizeof(WorldSpaceMapData) == 16, "MNAM is a 16-byte chunk");

// ONAM, 12 bytes: world map scale and the map's cell-space offset. InitializeData writes 1.0 to the scale.
struct WorldSpaceMapOffset
{
    float scale = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
};

static_assert(sizeof(WorldSpaceMapOffset) == 12, "ONAM is a 12-byte chunk");

// NAM0/NAM9 in memory. Load reduces duplicate tags: NAM0 only lowers the minimum and NAM9 only raises the maximum, so a
// later override can expand the box but never shrink it. The constructor starts the pair at the float extremes.
struct WorldSpaceBounds
{
    float minX = std::numeric_limits<float>::max();
    float minY = std::numeric_limits<float>::max();
    float maxX = -std::numeric_limits<float>::max();
    float maxY = -std::numeric_limits<float>::max();
    bool present = false;
};

// What a WRLD record supplies. The defaults are the values the reference constructor/InitializeData leave behind when
// the corresponding chunk is absent: flags bit 0 (small world) is set for a normal form, the map scale is 1.0, the
// land height is the engine's -2048 sea-level default (DAT_01031920) and the water height is 0.
struct WorldSpaceFields
{
    std::string editorId;                 // EDID
    std::string fullName;                 // FULL
    std::uint8_t flags = 0x01;            // DATA; bit 0 is the small-world flag
    FormId climate = 0;                   // CNAM
    FormId imageSpace = 0;                // INAM
    FormId worldWater = 0;                // NAM2
    FormId lodWater = 0;                  // NAM3
    float lodWaterHeight = 0.0f;          // NAM4
    FormId parentWorld = 0;               // WNAM
    std::uint16_t parentUseFlags = 0;     // PNAM; WNAM itself sets 0xffff, a later PNAM overrides it
    float defaultLandHeight = -2048.0f;   // DNAM
    float defaultWaterHeight = 0.0f;      // DNAM
    WorldSpaceMapData mapData;            // MNAM
    WorldSpaceMapOffset mapOffset;        // ONAM
    WorldSpaceBounds bounds;              // NAM0/NAM9
    FormId encounterZone = 0;             // XEZN
    FormId music = 0;                     // ZNAM
    std::string canopyTexture;            // NNAM
    std::string waterNoiseTexture;        // XNAM
    std::string error;
};

// TESWorldSpace::Load's switch: EDID, FULL, DATA, CNAM, INAM, NAM2/3/4, WNAM, PNAM, DNAM, MNAM, ONAM, NAM0/NAM9, XEZN,
// ZNAM, NNAM, XNAM. OBND, ICON, IMPS/IMPF, NAMS and OFST are skipped; they either feed another component
// (TESTexture, the impact-swap list, the per-file cell-offset map) or have no consumer in this port yet.
WorldSpaceFields decode_world_space(const std::uint8_t* payload, std::size_t size);

class TESWorldSpace : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 65;
    TESWorldSpace() noexcept { set_form_type(kFormType); }
    explicit TESWorldSpace(WorldSpaceFields fields);
    ~TESWorldSpace() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::uint8_t flags() const noexcept { return flags_; }
    bool small_world() const noexcept { return (flags_ & 0x01u) != 0; }
    FormId climate() const noexcept { return climate_; }
    FormId image_space() const noexcept { return imageSpace_; }
    FormId world_water() const noexcept { return worldWater_; }
    FormId lod_water() const noexcept { return lodWater_; }
    float lod_water_height() const noexcept { return lodWaterHeight_; }
    FormId parent_world() const noexcept { return parentWorld_; }
    std::uint16_t parent_use_flags() const noexcept { return parentUseFlags_; }
    float default_land_height() const noexcept { return defaultLandHeight_; }
    float default_water_height() const noexcept { return defaultWaterHeight_; }
    const WorldSpaceMapData& map_data() const noexcept { return mapData_; }
    const WorldSpaceMapOffset& map_offset() const noexcept { return mapOffset_; }
    const WorldSpaceBounds& bounds() const noexcept { return bounds_; }
    FormId encounter_zone() const noexcept { return encounterZone_; }
    FormId music() const noexcept { return music_; }
    const std::string& canopy_texture() const noexcept { return canopyTexture_; }
    const std::string& water_noise_texture() const noexcept { return waterNoiseTexture_; }

    // The override pair: ClearData/InitializeData then Load. reset restores the constructor defaults; assign copies a
    // later record's values over the kept strings.
    void reset() noexcept;
    void assign(const WorldSpaceFields& fields);

private:
    std::string editorId_;
    std::string fullName_;
    std::uint8_t flags_ = 0x01;
    FormId climate_ = 0;
    FormId imageSpace_ = 0;
    FormId worldWater_ = 0;
    FormId lodWater_ = 0;
    float lodWaterHeight_ = 0.0f;
    FormId parentWorld_ = 0;
    std::uint16_t parentUseFlags_ = 0;
    float defaultLandHeight_ = -2048.0f;
    float defaultWaterHeight_ = 0.0f;
    WorldSpaceMapData mapData_;
    WorldSpaceMapOffset mapOffset_;
    WorldSpaceBounds bounds_;
    FormId encounterZone_ = 0;
    FormId music_ = 0;
    std::string canopyTexture_;
    std::string waterNoiseTexture_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_world_space_record(void* memory, const void* record, std::size_t recordBytes);

// Worldspaces are allocated by ConstructObject, not the 104-case factory, so this registers through the object entry.
void register_world_space_form();
