#include "tes_weather.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("WTHR ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}

void read_colour_grid(const std::uint8_t* data, std::size_t rows, std::size_t times, std::size_t storedTimes,
                      WeatherColour* out) noexcept
{
    for (std::size_t row = 0; row < rows; ++row)
        for (std::size_t time = 0; time < times; ++time)
            out[row * times + time].value = read_u32(data + (row * storedTimes + time) * 4);
}
} // namespace

const std::string& TESWeather::emptyString() noexcept
{
    static const std::string empty;
    return empty;
}

TESWeather::TESWeather(WeatherFields fields)
    : editorId_(std::move(fields.editorId)), imageSpaceModifiers_(fields.imageSpaceModifiers),
      cloudTextures_(std::move(fields.cloudTextures)), legacyCloudTexture_(std::move(fields.legacyCloudTexture)),
      model_(std::move(fields.model)), cloudLayerCount_(fields.cloudLayerCount),
      cloudLayerSpeed_(fields.cloudLayerSpeed), cloudColours_(fields.cloudColours), colours_(fields.colours),
      fogDistances_(fields.fogDistances), hdr_(fields.hdr), data_(fields.data), sounds_(std::move(fields.sounds))
{
    set_form_type(kFormType);
}

WeatherFields decode_weather(const std::uint8_t* payload, std::size_t size)
{
    WeatherFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;
        const std::size_t chunk = field.payloadSize;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, chunk);
        }
        else if (tag == "DA00" || tag == "DA01" || tag == "DA02" || tag == "DA03" || tag == "DA04" || tag == "DA05" ||
                 tag == "DA06")
        {
            // The reference maps DA00..DA05 onto TESImageSpaceModifiableCountForm<6> and also handles DA06, which is
            // one past that component; the port keeps the seventh slot so the value is not lost.
            const std::size_t slot = static_cast<std::size_t>(tag[3] - '0');
            if (chunk < 4)
            {
                result.error = std::string("WTHR ") + std::string(tag) + " is shorter than 4 bytes";
                return result;
            }
            result.imageSpaceModifiers[slot] = read_u32(data);
        }
        else if (tag == "MNAM")
        {
            // LoadForm aliases MNAM to DA01 (the day image-space modifier).
            if (!read_form_id(data, chunk, result.imageSpaceModifiers[1], "MNAM", result.error))
                return result;
        }
        else if (tag == "DNAM")
        {
            result.cloudTextures[0] = read_c_string(data, chunk);
        }
        else if (tag == "CNAM")
        {
            result.cloudTextures[1] = read_c_string(data, chunk);
        }
        else if (tag == "ANAM")
        {
            result.cloudTextures[2] = read_c_string(data, chunk);
        }
        else if (tag == "BNAM")
        {
            result.cloudTextures[3] = read_c_string(data, chunk);
        }
        else if (tag == "ENAM")
        {
            // Legacy fifth texture: 0x00580990 writes cloudTexture[4] although the reference member has four entries.
            result.legacyCloudTexture = read_c_string(data, chunk);
        }
        else if (tag == "MODL")
        {
            result.model = read_c_string(data, chunk);
        }
        else if (tag == "LNAM")
        {
            if (chunk < 4)
            {
                result.error = "WTHR LNAM is shorter than 4 bytes";
                return result;
            }
            result.cloudLayerCount = static_cast<std::int32_t>(read_u32(data));
        }
        else if (tag == "ONAM")
        {
            if (chunk < WeatherFields::kCloudLayers)
            {
                result.error = "WTHR ONAM is shorter than 4 bytes";
                return result;
            }
            for (std::size_t i = 0; i < result.cloudLayerSpeed.size(); ++i)
                result.cloudLayerSpeed[i] = data[i];
        }
        else if (tag == "PNAM")
        {
            // 96 bytes is the FNV layout (4 layers x 6 times); 64 is the old 4x4 shape. An intermediate size cannot
            // fill the block and is treated as malformed.
            if (chunk >= WeatherFields::kCloudColourBytes)
            {
                read_colour_grid(data, WeatherFields::kCloudLayers, WeatherFields::kTimes, WeatherFields::kTimes,
                                 &result.cloudColours[0][0]);
            }
            else if (chunk == WeatherFields::kLegacyCloudColourBytes)
            {
                read_colour_grid(data, WeatherFields::kCloudLayers, WeatherFields::kTimes, 4, &result.cloudColours[0][0]);
            }
            else
            {
                result.error = "WTHR PNAM must be 64 or 96 bytes";
                return result;
            }
        }
        else if (tag == "NAM0")
        {
            // 240 bytes is FNV (10 types x 6 times); 160 is the old 10x4 shape.
            if (chunk >= WeatherFields::kColourBytes)
            {
                read_colour_grid(data, WeatherFields::kColourTypes, WeatherFields::kTimes, WeatherFields::kTimes,
                                 &result.colours[0][0]);
            }
            else if (chunk == WeatherFields::kLegacyColourBytes)
            {
                read_colour_grid(data, WeatherFields::kColourTypes, WeatherFields::kTimes, 4, &result.colours[0][0]);
            }
            else
            {
                result.error = "WTHR NAM0 must be 160 or 240 bytes";
                return result;
            }
        }
        else if (tag == "FNAM")
        {
            // The reference reads six floats when the chunk is full and endian-swaps only the first four otherwise;
            // a 16-byte legacy chunk therefore supplies the first four values and keeps the defaults for the powers.
            if (chunk >= WeatherFields::kFogBytes)
            {
                for (std::size_t i = 0; i < result.fogDistances.size(); ++i)
                    result.fogDistances[i] = read_f32(data + i * 4);
            }
            else if (chunk == WeatherFields::kLegacyFogBytes)
            {
                for (std::size_t i = 0; i < 4; ++i)
                    result.fogDistances[i] = read_f32(data + i * 4);
            }
            else
            {
                result.error = "WTHR FNAM must be 16 or 24 bytes";
                return result;
            }
        }
        else if (tag == "HNAM")
        {
            if (chunk < WeatherFields::kHdrBytes)
            {
                result.error = "WTHR HNAM is shorter than 56 bytes";
                return result;
            }
            for (std::size_t i = 0; i < result.hdr.size(); ++i)
                result.hdr[i] = read_f32(data + i * 4);
        }
        else if (tag == "DATA")
        {
            // 15 bytes is the FNV block; the 12-byte legacy block leaves the lightning colour at the reference's
            // 0xff fill. Only those two sizes can supply the named bytes.
            if (chunk >= WeatherData::kWireSize)
            {
                result.data.windSpeed = data[0];
                result.data.cloudSpeedLower = data[1];
                result.data.cloudSpeedUpper = data[2];
                result.data.transitionDelta = data[3];
                result.data.sunGlare = data[4];
                result.data.sunDamage = data[5];
                result.data.precipitationBeginFadeIn = data[6];
                result.data.precipitationEndFadeOut = data[7];
                result.data.thunderBeginFadeIn = data[8];
                result.data.thunderEndFadeOut = data[9];
                result.data.thunderFrequency = data[10];
                result.data.classification = data[11];
                result.data.lightningRed = data[12];
                result.data.lightningGreen = data[13];
                result.data.lightningBlue = data[14];
            }
            else if (chunk == WeatherData::kLegacyWireSize)
            {
                result.data.windSpeed = data[0];
                result.data.cloudSpeedLower = data[1];
                result.data.cloudSpeedUpper = data[2];
                result.data.transitionDelta = data[3];
                result.data.sunGlare = data[4];
                result.data.sunDamage = data[5];
                result.data.precipitationBeginFadeIn = data[6];
                result.data.precipitationEndFadeOut = data[7];
                result.data.thunderBeginFadeIn = data[8];
                result.data.thunderEndFadeOut = data[9];
                result.data.thunderFrequency = data[10];
                result.data.classification = data[11];
                result.data.lightningRed = 0xff;
                result.data.lightningGreen = 0xff;
                result.data.lightningBlue = 0xff;
            }
            else
            {
                result.error = "WTHR DATA must be 12 or 15 bytes";
                return result;
            }
        }
        else if (tag == "SNAM")
        {
            // GetChunkData(sound, sizeof(WeatherSound)) reads the FormId and the 4-byte type together.
            if (chunk < 8)
            {
                result.error = "WTHR SNAM is shorter than 8 bytes";
                return result;
            }
            WeatherSound sound;
            sound.formId = read_u32(data);
            sound.type = read_u32(data + 4);
            result.sounds.push_back(sound);
        }
        // Everything else (including OBND and the unused 304-byte INAM) is ignored, as the reference switch has no
        // default case and no port consumer exists for those values yet.
    }
    return result;
}

FormBase* construct_weather_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_weather(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESWeather(std::move(fields));
}

void register_weather_form()
{
    register_form_constructor(53, sizeof(TESWeather), &construct_weather_record);
}
