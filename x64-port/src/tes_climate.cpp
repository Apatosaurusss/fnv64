#include "tes_climate.hpp"

#include <algorithm>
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

std::int16_t read_s16(const std::uint8_t* data) noexcept
{
    const std::uint16_t raw = static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
    return static_cast<std::int16_t>(raw);
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// TESTexture::ReadTextureData (0x0048e3d0) strips one leading backslash after reading the chunk, and an empty chunk
// clears the name. Keeping the strip here makes a dumped FNAM/GNAM match the reference's stored path.
std::string read_texture_path(const std::uint8_t* data, std::size_t size)
{
    std::string path = read_c_string(data, size);
    if (!path.empty() && path.front() == '\\')
        path.erase(0, 1);
    return path;
}

bool require_size(ClimateFields& result, const char* tag, std::size_t size, std::size_t minimum)
{
    if (size < minimum)
    {
        result.error = std::string("CLMT ") + tag + " is shorter than " + std::to_string(minimum) + " bytes";
        return false;
    }
    return true;
}
} // namespace

const std::string& TESClimate::emptyString() noexcept
{
    static const std::string empty;
    return empty;
}

TESClimate::TESClimate(ClimateFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), weathers_(std::move(fields.weathers)),
      sunTextures_(std::move(fields.sunTextures)), starsModel_(std::move(fields.starsModel)),
      timeSettings_(fields.timeSettings)
{
    set_form_type(kFormType);
}

ClimateFields decode_climate(const std::uint8_t* payload, std::size_t size)
{
    ClimateFields result;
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
        else if (tag == "OBND")
        {
            // readOBNDSubRecord -> TESBoundObject::LoadBoundData reads exactly 12 bytes into two int16[3] corners.
            if (!require_size(result, "OBND", chunk, 12))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "WLST")
        {
            // Packed array: 12 bytes per entry (weather FormId, chance, optional chance-global FormId). The reference
            // computes chunkSize / 12, so a partial trailing entry cannot be represented; the port rejects it instead.
            if (chunk % ClimateFields::kWeatherEntryBytes != 0)
            {
                result.error = "CLMT WLST is not a whole number of 12-byte entries";
                return result;
            }
            const std::size_t count = chunk / ClimateFields::kWeatherEntryBytes;
            if (count == 0)
                continue;   // LoadWeatherListChunk does nothing for a zero-length chunk and does not flush.
            // A non-empty chunk flushes the list first, so the last non-empty WLST wins.
            result.weathers.clear();
            result.weathers.reserve(count);
            for (std::size_t i = 0; i < count; ++i)
            {
                const auto* entry = data + i * ClimateFields::kWeatherEntryBytes;
                ClimateWeather weather;
                weather.weather = read_u32(entry);
                weather.chance = read_u32(entry + 4);
                weather.chanceVar = read_u32(entry + 8);
                result.weathers.push_back(weather);
            }
            // LoadWeatherListChunk ends with Sort(CompareSecondElement). That comparator returns -1 when the left
            // chance is greater, so the list is ordered by decreasing chance; ties keep file order.
            std::stable_sort(result.weathers.begin(), result.weathers.end(),
                             [](const ClimateWeather& left, const ClimateWeather& right) {
                                 return left.chance > right.chance;
                             });
        }
        else if (tag == "FNAM")
        {
            result.sunTextures[0] = read_texture_path(data, chunk);
        }
        else if (tag == "GNAM")
        {
            result.sunTextures[1] = read_texture_path(data, chunk);
        }
        else if (tag == "MODL")
        {
            // TESModel::LoadModelData stores the path as read; there is no leading-backslash strip here.
            result.starsModel = read_c_string(data, chunk);
        }
        else if (tag == "TNAM")
        {
            // GetChunkData(m_ucTimeSettings, 6); a longer chunk supplies the first six bytes and the rest is not read.
            if (!require_size(result, "TNAM", chunk, ClimateFields::kTimeBytes))
                return result;
            for (std::size_t i = 0; i < result.timeSettings.size(); ++i)
                result.timeSettings[i] = data[i];
        }
        // HNAM..PNAM are part of Load's case list but every tag from HNAM (0x4d414e48) on has no reader, and any
        // other tag has no case at all, so both groups are skipped.
    }
    return result;
}

FormBase* construct_climate_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_climate(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESClimate(std::move(fields));
}

void register_climate_form()
{
    register_form_constructor(54, sizeof(TESClimate), &construct_climate_record);
}
