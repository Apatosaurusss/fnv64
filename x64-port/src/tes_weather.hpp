#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESWeather (WTHR, form type 53).
//
// Reference shape: TESForm + TESImageSpaceModifiableCountForm<6> and 11 members; the reference asserts 0x36c. The port
// keeps the values the sky/weather code reads - editor ID, the image-space links, cloud textures/speeds/colours, the
// cloud-layer count, the 10x6 weather colour block, fog distances, HDR parameters, the 15-byte weather data block and
// the weather-sound list - and lets the compiler choose the size.
//
// TESWeather::TESWeather is 0x005807f0, ResetFormData 0x00581b40, InitItem 0x00581b00, LoadForm 0x00580990,
// ClearData 0x00581be0, MakeDefault 0x00581c00, Save 0x005813d0, Compare 0x00581880 and Copy 0x00581630.
// WeatherSound::WeatherSound is 0x005813b0 and WeatherSoundList::ClearWeatherSounds 0x00581f50.
//
// The record switch of LoadForm (0x00580990):
//   EDID 0x44494445  editor ID (chunk is read as text)
//   OBND 0x444e424f  bound volume (12 bytes; no consumer in the port yet, skipped)
//   DA00 0x30304144  image-space modifier slot 0, FormId (4 bytes; sunrise)
//   DA01 0x31304144  image-space modifier slot 1, FormId (day); MNAM 0x4d414e4d is the same slot
//   DA02 0x32304144  image-space modifier slot 2, FormId (sunset)
//   DA03 0x33304144  image-space modifier slot 3, FormId (night)
//   DA04 0x34304144  image-space modifier slot 4, FormId (high noon)
//   DA05 0x35304144  image-space modifier slot 5, FormId (midnight)
//   DA06 0x36304144  image-space modifier slot 6, FormId (legacy seventh; see below)
//   DNAM 0x4d414e44  cloud texture layer 0 (upper)
//   CNAM 0x4d414e43  cloud texture layer 1 (horizon)
//   ANAM 0x4d414e41  cloud texture layer 2 (lower)
//   BNAM 0x4d414e42  cloud texture layer 3
//   ENAM 0x4d414e45  legacy fifth cloud texture; the reference writes cloudTexture[4], past its 4-element member
//   MODL 0x4c444f4d  precipitation model path (TESModel)
//   LNAM 0x4d414e4c  cloud layer count, int32 (4 bytes; ResetFormData sets 3)
//   ONAM 0x4d414e4f  four cloud-layer speeds, u8[4]
//   PNAM 0x4d414e50  cloud layer colours, 4 layers x 6 times x 4 bytes = 96 (legacy: 4x4 = 64)
//   NAM0 0x304d414e  weather colours, 10 types x 6 times x 4 bytes = 240 (legacy: 10x4 = 160)
//   FNAM 0x4d414e46  six fog distances (6 floats = 24; legacy: first 4 floats = 16)
//   HNAM 0x4d414e48  fourteen HDR parameters (14 floats = 56)
//   INAM 0x4d414e49  two ImageSpaceModifierParameterData blocks (304 bytes; unused, skipped)
//   DATA 0x41544144  fifteen weather-data bytes (legacy: 12, with the lightning colour forced to 0xff)
//   SNAM 0x4d414e53  weather sound: FormId + type, 4 + 4 bytes; repeated
// Unknown tags are skipped, as the reference switch has no default case.
//
// FNV has no NAM1..NAM6, RNAM, QNAM or JNAM subrecords in WTHR; those belong to the later/Oblivion layouts. The whole
// per-time colour set lives in NAM0 and the cloud-layer colours in PNAM. There is no ICON in WTHR.
//
// Colours are stored as the reference stores them: a little-endian 32-bit word holding R in the low byte, then G, B
// and an unused byte. The xEdit names are "Red, Green, Blue, Unused"; MakeDefault writes 0x00RRGGBB-shaped constants.
//
// The NAM0 types, in file order, are: Sky-Upper, Fog, Unused, Ambient, Sunlight, Sun, Stars, Sky-Lower, Horizon,
// Unused. The six times are: Sunrise, Day, Sunset, Night, High Noon, Midnight. PNAM uses the same six times per layer.

struct WeatherColour
{
    std::uint32_t value = 0;

    std::uint8_t red() const noexcept { return static_cast<std::uint8_t>(value); }
    std::uint8_t green() const noexcept { return static_cast<std::uint8_t>(value >> 8); }
    std::uint8_t blue() const noexcept { return static_cast<std::uint8_t>(value >> 16); }
    std::uint8_t alpha() const noexcept { return static_cast<std::uint8_t>(value >> 24); }
};

// The 15-byte DATA payload, in file order. The reference does not name these itself; the names are xEdit's.
struct WeatherData
{
    static constexpr std::size_t kWireSize = 15;
    static constexpr std::size_t kLegacyWireSize = 12;

    std::uint8_t windSpeed = 0;                       // 0
    std::uint8_t cloudSpeedLower = 0;                 // 1
    std::uint8_t cloudSpeedUpper = 0;                 // 2
    std::uint8_t transitionDelta = 0;                 // 3
    std::uint8_t sunGlare = 0;                        // 4
    std::uint8_t sunDamage = 0;                       // 5
    std::uint8_t precipitationBeginFadeIn = 0;        // 6
    std::uint8_t precipitationEndFadeOut = 0;         // 7
    std::uint8_t thunderBeginFadeIn = 0;              // 8
    std::uint8_t thunderEndFadeOut = 0;               // 9
    std::uint8_t thunderFrequency = 0;                // 10
    std::uint8_t classification = 0;                  // 11; wbWthrDataClassification
    std::uint8_t lightningRed = 0;                    // 12
    std::uint8_t lightningGreen = 0;                  // 13
    std::uint8_t lightningBlue = 0;                   // 14
};

// One SNAM entry. The reference stores two 32-bit values and endian-swaps both.
struct WeatherSound
{
    FormId formId = 0;
    std::uint32_t type = 0;
};

// What a WTHR record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct WeatherFields
{
    static constexpr std::size_t kColourTypes = 10;
    static constexpr std::size_t kTimes = 6;
    static constexpr std::size_t kCloudLayers = 4;

    static constexpr std::size_t kColourBytes = kColourTypes * kTimes * 4;              // NAM0 240
    static constexpr std::size_t kLegacyColourBytes = kColourTypes * 4 * 4;             // NAM0 160
    static constexpr std::size_t kCloudColourBytes = kCloudLayers * kTimes * 4;         // PNAM 96
    static constexpr std::size_t kLegacyCloudColourBytes = kCloudLayers * 4 * 4;        // PNAM 64
    static constexpr std::size_t kFogBytes = 6 * 4;                                     // FNAM 24
    static constexpr std::size_t kLegacyFogBytes = 4 * 4;                               // FNAM 16
    static constexpr std::size_t kHdrBytes = 14 * 4;                                    // HNAM 56

    std::string editorId;                                                        // EDID
    std::array<FormId, 7> imageSpaceModifiers{};                                 // DA00..DA06; MNAM aliases DA01
    std::array<std::string, kCloudLayers> cloudTextures;                         // DNAM, CNAM, ANAM, BNAM
    std::string legacyCloudTexture;                                              // ENAM (reference slot 4)
    std::string model;                                                           // MODL
    std::int32_t cloudLayerCount = 3;                                            // LNAM; ResetFormData
    std::array<std::uint8_t, kCloudLayers> cloudLayerSpeed{};                    // ONAM
    std::array<std::array<WeatherColour, kTimes>, kCloudLayers> cloudColours{};   // PNAM
    std::array<std::array<WeatherColour, kTimes>, kColourTypes> colours{};        // NAM0
    std::array<float, 6> fogDistances{0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f};        // FNAM
    std::array<float, 14> hdr{};                                                 // HNAM
    WeatherData data;                                                            // DATA
    std::vector<WeatherSound> sounds;                                            // SNAM
    std::string error;
};

// TESWeather::LoadForm (0x00580990). Unknown tags are ignored, as the reference switch has no default case. Fixed-size
// chunks shorter than their reader are errors rather than defaults; the two legacy shapes the reference accepts are
// decoded rather than rejected.
WeatherFields decode_weather(const std::uint8_t* payload, std::size_t size);

class TESWeather : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 53;
    static constexpr std::size_t kDataSize = WeatherData::kWireSize;
    static constexpr std::size_t kColourBlockSize = WeatherFields::kColourBytes;
    static constexpr std::size_t kCloudColourBlockSize = WeatherFields::kCloudColourBytes;
    static constexpr std::size_t kFogSize = WeatherFields::kFogBytes;
    static constexpr std::size_t kHdrSize = WeatherFields::kHdrBytes;

    TESWeather() noexcept { set_form_type(kFormType); }
    explicit TESWeather(WeatherFields fields);
    ~TESWeather() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::array<FormId, 7>& image_space_modifiers() const noexcept { return imageSpaceModifiers_; }
    FormId image_space_modifier(std::size_t slot) const noexcept
    {
        return slot < imageSpaceModifiers_.size() ? imageSpaceModifiers_[slot] : 0;
    }
    const std::array<std::string, WeatherFields::kCloudLayers>& cloud_textures() const noexcept
    {
        return cloudTextures_;
    }
    const std::string& cloud_texture(std::size_t layer) const noexcept
    {
        return layer < cloudTextures_.size() ? cloudTextures_[layer] : emptyString();
    }
    const std::string& legacy_cloud_texture() const noexcept { return legacyCloudTexture_; }
    const std::string& model() const noexcept { return model_; }
    std::int32_t cloud_layer_count() const noexcept { return cloudLayerCount_; }
    const std::array<std::uint8_t, WeatherFields::kCloudLayers>& cloud_layer_speed() const noexcept
    {
        return cloudLayerSpeed_;
    }
    const std::array<std::array<WeatherColour, WeatherFields::kTimes>, WeatherFields::kCloudLayers>& cloud_colours()
        const noexcept
    {
        return cloudColours_;
    }
    const std::array<std::array<WeatherColour, WeatherFields::kTimes>, WeatherFields::kColourTypes>& colours()
        const noexcept
    {
        return colours_;
    }
    const std::array<float, 6>& fog_distances() const noexcept { return fogDistances_; }
    const std::array<float, 14>& hdr_data() const noexcept { return hdr_; }
    const WeatherData& data() const noexcept { return data_; }
    std::uint8_t classification() const noexcept { return data_.classification; }
    const std::vector<WeatherSound>& sounds() const noexcept { return sounds_; }

private:
    static const std::string& emptyString() noexcept;

    std::string editorId_;
    std::array<FormId, 7> imageSpaceModifiers_{};
    std::array<std::string, WeatherFields::kCloudLayers> cloudTextures_;
    std::string legacyCloudTexture_;
    std::string model_;
    std::int32_t cloudLayerCount_ = 3;
    std::array<std::uint8_t, WeatherFields::kCloudLayers> cloudLayerSpeed_{};
    std::array<std::array<WeatherColour, WeatherFields::kTimes>, WeatherFields::kCloudLayers> cloudColours_{};
    std::array<std::array<WeatherColour, WeatherFields::kTimes>, WeatherFields::kColourTypes> colours_{};
    std::array<float, 6> fogDistances_{0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f};
    std::array<float, 14> hdr_{};
    WeatherData data_;
    std::vector<WeatherSound> sounds_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_weather_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 53 with the factory. Safe to call more than once.
void register_weather_form();
