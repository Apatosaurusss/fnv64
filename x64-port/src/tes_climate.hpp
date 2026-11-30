#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND, shared with every TESBoundObject

// TESClimate (form type 54, record CLMT).
//
// Reference shape: TESForm, TESModel m_kStarsModel (+0x18), TESWeatherList weatherList (+0x30), TESTexture
// m_kSunTextures[2] (+0x38), unsigned char m_ucTimeSettings[6] (+0x50) and two padding bytes; the reference asserts
// 0x58. The port keeps the values the sky code reads and lets the compiler choose the size.
//
// Entry points: TESClimate::TESClimate 0x0052aaa0, ResetFormData 0x0052ac20, SetMoonPhaseDays 0x0052ac50,
// MakeDefault 0x0052b0f0, Load 0x0052ac90, Save 0x0052ae80, Compare 0x0052afe0, CopyFrom 0x0052af10, ~TESClimate
// 0x0052ab80, SetUsesMasser 0x0052b260, SetUsesSecunda 0x0052b2c0 and GetTransTime 0x00595f10.
// The weather list is TESWeatherList::LoadWeatherListChunk 0x00582940 (WeatherEntry::WeatherEntry 0x00824340); its
// sort predicate CompareSecondElement is 0x00582be0. Textures go through TESTexture::ReadTextureData 0x0048e3d0 and
// the stars model through TESModel::LoadModelData 0x004892d0.
//
// The record switch of Load (0x0052ac90):
//   EDID 0x44494445  editor ID; the chunk is handed to a C-string consumer (GetChunkData(buffer, 0x200))
//   OBND 0x444e424f  bound volume, exactly 12 bytes (TESBoundObject::LoadBoundData, 0x0050e810)
//   WLST 0x54534c57  weather list; see below. There is no FNAM weather list in a CLMT record.
//   FNAM 0x4d414e46  sun texture path (TESTexture slot 0)
//   GNAM 0x4d414e47  sun-glare texture path (TESTexture slot 1)
//   HNAM..PNAM       the rest of the 11-tag FNAM..PNAM run. Load only handles FNAM and GNAM
//                    (`chunk - 0x4d414e46 < 2`); HNAM 0x4d414e48 through PNAM 0x4d414e50 fall through with no reader.
//   MODL 0x4c444f4d  stars model path (TESModel::LoadModelData); MODT/MODD/MOSD/MODS are not in this switch
//   TNAM 0x4d414e54  timing block, 6 bytes (GetChunkData(m_ucTimeSettings, 6))
// Load has no default case, so an unknown tag is skipped. A fixed-size chunk shorter than its reader (OBND 12, TNAM 6)
// is a malformed record, not a default.
//
// WLST is a packed array, not a tag-per-value run: each entry is exactly 12 bytes and there is no per-entry tag.
//   +0  FormId weather     the TESWeather, endian-swapped and remapped per file
//   +4  u32    chance      the weighting used when no chance global is set
//   +8  FormId chanceVar   an optional TESGlobal overriding `chance`; 0 when absent
// LoadWeatherListChunk counts `chunkSize / 12` entries, reads them all in one GetChunkData, AddHead()s a WeatherEntry
// for each, then sorts the list with CompareSecondElement (descending chance). The decoder below keeps the entries in
// file order and leaves the ordering decision to the consumer; the reference's post-load order is by decreasing
// chance. A non-empty WLST replaces the list (FlushList runs before reading); a zero-length WLST does nothing.
//
// TNAM, in file order:
//   [0] sunrise begin   [1] sunrise end   [2] sunset begin   [3] sunset end
//   [4] volatility      [5] moons: bit 0x80 Masser, bit 0x40 Secunda, bits 0x00..0x3f moon phase days
// GetTransTime (0x00595f10) returns m_ucTimeSettings[index] for index 0..3 and zero otherwise, which is why only the
// four sunrise/sunset bytes are readable through the sky code.
// ResetFormData zeroes all six bytes and then SetMoonPhaseDays(3), so a freshly reset climate has phase days 3 and
// both moon flags clear. MakeDefault raises Masser and Secunda and writes 36/42/108/114 into bytes 0..3.

// One WLST entry, 12 bytes on the wire. The reference's WeatherEntry is 12 bytes in memory too (pointer, chance,
// pointer) but the file layout is three 32-bit FormIds/values.
struct ClimateWeather
{
    FormId weather = 0;       // +0
    std::uint32_t chance = 0; // +4
    FormId chanceVar = 0;     // +8; TESGlobal, 0 when none
};

// What a CLMT record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct ClimateFields
{
    static constexpr std::size_t kSunTextureCount = 2;
    static constexpr std::size_t kTimeBytes = 6;
    static constexpr std::size_t kWeatherEntryBytes = 12;

    static constexpr std::size_t kSunriseBegin = 0;
    static constexpr std::size_t kSunriseEnd = 1;
    static constexpr std::size_t kSunsetBegin = 2;
    static constexpr std::size_t kSunsetEnd = 3;
    static constexpr std::size_t kVolatility = 4;
    static constexpr std::size_t kMoons = 5;
    static constexpr std::size_t kTransTimeCount = 4;   // GetTransTime's readable range

    static constexpr std::uint8_t kMasserFlag = 0x80;
    static constexpr std::uint8_t kSecundaFlag = 0x40;
    static constexpr std::uint8_t kMoonPhaseMask = 0x3f;
    static constexpr std::uint8_t kDefaultMoonPhaseDays = 3;   // ResetFormData -> SetMoonPhaseDays(3)

    std::string editorId;                                            // EDID
    BoundVolume bounds;                                              // OBND
    std::vector<ClimateWeather> weathers;                            // WLST, file order
    std::array<std::string, kSunTextureCount> sunTextures;           // FNAM, GNAM
    std::string starsModel;                                          // MODL
    std::array<std::uint8_t, kTimeBytes> timeSettings{0, 0, 0, 0, 0, kDefaultMoonPhaseDays}; // TNAM
    std::string error;
};

// Decodes EDID, OBND, WLST, FNAM, GNAM, MODL and TNAM. Unknown tags are ignored, as the reference switch has no
// default case. WLST refuses a payload that is not a whole number of 12-byte entries; OBND and TNAM refuse a chunk
// shorter than 12 and 6 bytes respectively.
ClimateFields decode_climate(const std::uint8_t* payload, std::size_t size);

class TESClimate : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 54;
    static constexpr std::size_t kTimeBytes = ClimateFields::kTimeBytes;
    static constexpr std::size_t kWeatherEntrySize = ClimateFields::kWeatherEntryBytes;

    TESClimate() noexcept { set_form_type(kFormType); }
    explicit TESClimate(ClimateFields fields);
    ~TESClimate() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::vector<ClimateWeather>& weathers() const noexcept { return weathers_; }
    const std::array<std::string, ClimateFields::kSunTextureCount>& sun_textures() const noexcept
    {
        return sunTextures_;
    }
    const std::string& sun_texture(std::size_t slot) const noexcept
    {
        return slot < sunTextures_.size() ? sunTextures_[slot] : emptyString();
    }
    const std::string& stars_model() const noexcept { return starsModel_; }

    const std::array<std::uint8_t, ClimateFields::kTimeBytes>& time_settings() const noexcept
    {
        return timeSettings_;
    }
    // TESClimate::GetTransTime (0x00595f10): bytes 0..3, zero for any other index.
    std::uint8_t trans_time(std::size_t index) const noexcept
    {
        return index < ClimateFields::kTransTimeCount ? timeSettings_[index] : 0;
    }
    std::uint8_t sunrise_begin() const noexcept { return timeSettings_[ClimateFields::kSunriseBegin]; }
    std::uint8_t sunrise_end() const noexcept { return timeSettings_[ClimateFields::kSunriseEnd]; }
    std::uint8_t sunset_begin() const noexcept { return timeSettings_[ClimateFields::kSunsetBegin]; }
    std::uint8_t sunset_end() const noexcept { return timeSettings_[ClimateFields::kSunsetEnd]; }
    std::uint8_t volatility() const noexcept { return timeSettings_[ClimateFields::kVolatility]; }

    std::uint8_t moons() const noexcept { return timeSettings_[ClimateFields::kMoons]; }
    bool uses_masser() const noexcept { return (moons() & ClimateFields::kMasserFlag) != 0; }
    bool uses_secunda() const noexcept { return (moons() & ClimateFields::kSecundaFlag) != 0; }
    std::uint8_t moon_phase_days() const noexcept
    {
        return static_cast<std::uint8_t>(moons() & ClimateFields::kMoonPhaseMask);
    }

    // TESClimate::SetUsesMasser / SetUsesSecunda / SetMoonPhaseDays keep the upper two bits of the moons byte.
    void set_uses_masser(bool uses) noexcept
    {
        timeSettings_[ClimateFields::kMoons] = static_cast<std::uint8_t>(
            uses ? (moons() | ClimateFields::kMasserFlag) : (moons() & ~ClimateFields::kMasserFlag));
    }
    void set_uses_secunda(bool uses) noexcept
    {
        timeSettings_[ClimateFields::kMoons] = static_cast<std::uint8_t>(
            uses ? (moons() | ClimateFields::kSecundaFlag) : (moons() & ~ClimateFields::kSecundaFlag));
    }
    void set_moon_phase_days(std::uint8_t days) noexcept
    {
        timeSettings_[ClimateFields::kMoons] = static_cast<std::uint8_t>(
            (moons() & static_cast<std::uint8_t>(~ClimateFields::kMoonPhaseMask)) |
            (days & ClimateFields::kMoonPhaseMask));
    }

private:
    static const std::string& emptyString() noexcept;

    std::string editorId_;
    BoundVolume bounds_;
    std::vector<ClimateWeather> weathers_;
    std::array<std::string, ClimateFields::kSunTextureCount> sunTextures_;
    std::string starsModel_;
    std::array<std::uint8_t, ClimateFields::kTimeBytes> timeSettings_{
        0, 0, 0, 0, 0, ClimateFields::kDefaultMoonPhaseDays};
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_climate_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 54 with the factory. Safe to call more than once.
void register_climate_form();
