#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND, shared with the other bound forms

// TESRegion (form type 55, record REGN).
//
// Reference shape: TESForm, RegionDataList* m_pRegionDataList (+0x18), BSSimpleList<RegionPointList*>* pRegionPointList
// (+0x1c), TESWorldSpace* m_pContainingWorldspace (+0x20), TESWeather* m_pRegionWeather (+0x24), float fWeatherChance
// (+0x28) and float m_kDiffuseColor[3] (+0x2c); the reference asserts 0x38. The port keeps the values a plugin record
// supplies and lets the compiler choose the size.
//
// Entry points: TESRegion::TESRegion 0x004f0770, ~TESRegion 0x004f08c0, Load 0x004f0b10, SaveForm 0x004f0a40,
// ClearData 0x004f0ef0, InitItem 0x004f0f80, UpdateWeather 0x004f1050 and Clone 0x004f10d0. The region data manager's
// ApplyEntry is 0x004f3a00 and TESRegionData::ApplyEntry/SetPriority are 0x004f1560/0x004f15c0. Point lists come from
// RegionPointList::TESRegionPointList_LoadPoints 0x004f79f0, Validate 0x004f81e0 and Clear 0x004f7dd0. The shared
// weather list is TESWeatherList::LoadWeatherListChunk 0x00582940 with WeatherEntry::WeatherEntry 0x00824340.
//
// The record switch of Load (0x004f0b10):
//   EDID 0x44494445  editor ID; the chunk is handed to a C-string consumer
//   OBND 0x444e424f  bound volume; TESForm::readOBNDSubRecord reads the 12-byte TESBoundObject block
//   WNAM 0x4d414e57  containing worldspace FormID, 4 bytes
//   RPLI 0x494c5052  opens a region point list; the payload is the 4-byte "edge fall-off" distance
//   RPLD 0x444c5052  appends to the current point list; an array of NiPoint2 (8 bytes per point)
//   RDAT 0x54414452  opens a region data entry; the 8-byte RegionDataEntry header
//   ... and the region-data subrecords handled by TESRegionDataManager::ApplyEntry:
//       RDOT 0x544f4452 objects, RDWT 0x54574452 weather, RDMP 0x504d4452 map, RDGS 0x53474452 grass,
//       RDSD 0x44534452/RDSB 0x42534452/RDSI 0x49534452/RDMD 0x444d4452 sounds, RDLN 0x4e4c4452 and
//       ICON 0x4e4f4349 landscape, RDID 0x44494452 imposter.
// Load has no default case, so an unknown tag is skipped. A fixed-size chunk shorter than its reader is a malformed
// record, not a default.
//
// RCLR 0x524c4352 (map colour) is not in the decompiled Load switch, but every one of the 319 retail REGN records across
// the ten installed GOG plugins carries it and xEdit marks it required. It is four bytes: red, green, blue, unused. The
// port reads it; the reference's constructor starts m_kDiffuseColor at (0, 0, 0).
//
// The area list has no per-entry type byte and no size field. FNV's only on-disk area shape is the polygon ring:
//   RPLI  4-byte uint32 edge fall-off, which also starts a new area
//   RPLD  8 bytes per point (float x, float y); a partial trailing point is malformed
// An area is therefore the RPLI/RPLD pair, repeated. The Creation Kit concepts of point/edge/rectangle/circle are all
// serialized as this same point ring: a point area has one point, an edge two, a rectangle four, and a circle a sampled
// ring. The reference builds a RegionPointList per RPLI and AddHead()s each RPLD point, so its in-memory ring is the
// reverse of file order; the port keeps file order, like the climate weather list, and leaves ring orientation to the
// consumer. Validate prunes lists with fewer than three points or self-intersections; the data class retains the ring
// and its bbox without running computational geometry.
//
// RDAT is an 8-byte RegionDataEntry: uint32 data id, uint8 override flag, uint8 priority, uint16 unused. The reference
// applies a priority only when it is at most 100 and otherwise keeps the constructor's 50. The subrecords that follow
// RDAT are attached to the entry that opened the run. RDWT is a packed weather list, 12 bytes per entry (weather FormID,
// uint32 chance, optional chance-global FormID), exactly like CLMT's WLST; a partial entry is malformed. RDMP is the
// region map name as a C string. Everything else is retained as a raw tagged payload because its consumers are not
// ported yet.

// One RPLD point, an NiPoint2 on the wire.
struct RegionPoint
{
    float x = 0.0f;
    float y = 0.0f;
};

// Axis-aligned bounds of one area, computed from its decoded points.
struct RegionBounds
{
    float minX = 0.0f;
    float minY = 0.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
    bool present = false;
};

// One region area: one RPLI plus the RPLD points that follow it.
struct RegionArea
{
    std::uint32_t edgeFalloff = 0;          // RPLI; RegionPointList::m_uiDistanceInsideAtMax
    std::vector<RegionPoint> points;        // RPLD, file order
    std::vector<std::uint8_t> payload;      // raw RPLD bytes, 8 per point
    RegionBounds bounds;
};

// One RDWT weather entry, 12 bytes on the wire (same shape as ClimateWeather).
struct RegionWeather
{
    FormId weather = 0;         // +0
    std::uint32_t chance = 0;   // +4
    FormId chanceVar = 0;       // +8; TESGlobal, 0 when none
};

// A region-data subrecord attached to the RDAT entry that precedes it.
struct RegionDataSubrecord
{
    std::array<char, 4> tag{};
    std::vector<std::uint8_t> payload;
};

// RDAT ids, as used by TESRegionDataManager::GetRegionDataForID (0x004f3690) and UpdateWeather's GetDataByType(3).
enum class RegionDataType : std::uint32_t
{
    none = 0,
    general = 1,
    objects = 2,
    weather = 3,
    map = 4,
    landscape = 5,
    grass = 6,
    sound = 7,
    imposter = 8,
};

// One RDAT run: the 8-byte header and the region-data subrecords that follow it.
struct RegionDataEntry
{
    std::uint32_t type = 0;                  // RDAT +0; compare with RegionDataType
    std::uint8_t override = 0;               // RDAT +4, TESRegionData::bOverride
    std::uint8_t priority = 50;              // RDAT +5, already clamped like SetPriority
    std::vector<RegionDataSubrecord> subrecords;   // raw tagged payloads after the header
    std::vector<RegionWeather> weathers;     // decoded RDWT, file order
    std::string mapName;                     // decoded RDMP
};

// RCLR, four bytes: red, green, blue, unused.
struct RegionColor
{
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::uint8_t unused = 0;
    bool present = false;
};

// What a REGN record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct RegionFields
{
    static constexpr std::size_t kColorBytes = 4;
    static constexpr std::size_t kWorldspaceBytes = 4;
    static constexpr std::size_t kEdgeFalloffBytes = 4;
    static constexpr std::size_t kPointBytes = 8;
    static constexpr std::size_t kDataHeaderBytes = 8;
    static constexpr std::size_t kWeatherEntryBytes = 12;
    static constexpr std::size_t kBoundsBytes = 12;
    static constexpr std::uint8_t kDefaultPriority = 50;
    static constexpr float kDefaultWeatherChance = -1.0f;

    std::string editorId;                    // EDID
    RegionColor color;                       // RCLR
    FormId worldspace = 0;                   // WNAM
    BoundVolume bounds;                      // OBND (FNV REGN records do not carry one in retail data)
    float weatherChance = kDefaultWeatherChance;   // constructor default; Load never writes it
    std::vector<RegionArea> areas;           // RPLI + RPLD runs, in record order
    std::vector<RegionDataEntry> dataEntries;      // RDAT runs, in record order
    std::string error;
};

// Decodes EDID, RCLR, WNAM, OBND, the RPLI/RPLD area runs and the RDAT region-data runs above. Unknown tags are
// ignored, as the reference switch has no default case. Short fixed-size chunks (RCLR 4, WNAM 4, RPLI 4, RDAT 8,
// OBND 12) and a non-whole RPLD/RDWT entry are errors; a RPLD with no open RPLI is ignored like the reference.
RegionFields decode_region(const std::uint8_t* payload, std::size_t size);

class TESRegion final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 55;
    static constexpr std::size_t kPointBytes = RegionFields::kPointBytes;
    static constexpr std::size_t kWeatherEntryBytes = RegionFields::kWeatherEntryBytes;

    TESRegion() noexcept { set_form_type(kFormType); }
    explicit TESRegion(RegionFields fields);
    ~TESRegion() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const RegionColor& color() const noexcept { return color_; }
    FormId worldspace() const noexcept { return worldspace_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    float weather_chance() const noexcept { return weatherChance_; }
    const std::vector<RegionArea>& areas() const noexcept { return areas_; }
    std::size_t area_count() const noexcept { return areas_.size(); }
    const RegionArea* area(std::size_t index) const noexcept
    {
        return index < areas_.size() ? &areas_[index] : nullptr;
    }
    const std::vector<RegionDataEntry>& data_entries() const noexcept { return dataEntries_; }
    std::size_t data_entry_count() const noexcept { return dataEntries_.size(); }
    const RegionDataEntry* data_entry(std::size_t index) const noexcept
    {
        return index < dataEntries_.size() ? &dataEntries_[index] : nullptr;
    }
    // TESRegion::UpdateWeather (0x004f1050) looks for the first weather entry and returns its primary weather.
    const RegionWeather* primary_weather() const noexcept;

private:
    std::string editorId_;
    RegionColor color_;
    FormId worldspace_ = 0;
    BoundVolume bounds_;
    float weatherChance_ = RegionFields::kDefaultWeatherChance;
    std::vector<RegionArea> areas_;
    std::vector<RegionDataEntry> dataEntries_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_region_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 55 with the factory. Safe to call more than once.
void register_region_form();
