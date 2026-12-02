#include "tes_region.hpp"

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

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// The engine hands these chunks to a C-string consumer, so the terminator is optional and a missing one means "the
// whole chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(RegionFields& result, const char* tag, std::size_t size, std::size_t minimum)
{
    if (size < minimum)
    {
        result.error = std::string("REGN ") + tag + " is shorter than " + std::to_string(minimum) + " bytes";
        return false;
    }
    return true;
}

// The tags TESRegion::Load routes to TESRegionDataManager::ApplyEntry. RDAT itself opens the run and is handled by the
// caller. RDOB/RDOJ are in the reference's case list beside RDOT; retail records use RDOT.
bool is_region_data_subrecord(std::string_view tag) noexcept
{
    return tag == "RDOB" || tag == "RDSB" || tag == "RDID" || tag == "RDSD" || tag == "RDMD" || tag == "RDSI" ||
           tag == "RDMP" || tag == "RDLN" || tag == "RDOJ" || tag == "ICON" || tag == "RDOT" || tag == "RDGS" ||
           tag == "RDWT";
}

void add_point(RegionArea& area, float x, float y)
{
    if (!area.bounds.present)
    {
        area.bounds.minX = area.bounds.maxX = x;
        area.bounds.minY = area.bounds.maxY = y;
        area.bounds.present = true;
    }
    else
    {
        if (x < area.bounds.minX)
            area.bounds.minX = x;
        if (x > area.bounds.maxX)
            area.bounds.maxX = x;
        if (y < area.bounds.minY)
            area.bounds.minY = y;
        if (y > area.bounds.maxY)
            area.bounds.maxY = y;
    }
    area.points.push_back({x, y});
}

// RDWT is TESWeatherList::LoadWeatherListChunk's packed 12-byte array. A zero-length chunk does nothing; a non-empty
// one flushes the list first, so the last RDWT of an entry wins. The reference sorts by decreasing chance afterwards;
// the port keeps file order, as the climate decoder does.
bool decode_weather_list(RegionFields& result, RegionDataEntry& entry, const std::uint8_t* data, std::size_t size)
{
    if (size % RegionFields::kWeatherEntryBytes != 0)
    {
        result.error = "REGN RDWT is not a whole number of 12-byte entries";
        return false;
    }
    if (size == 0)
        return true;
    entry.weathers.clear();
    const std::size_t count = size / RegionFields::kWeatherEntryBytes;
    entry.weathers.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto* raw = data + i * RegionFields::kWeatherEntryBytes;
        entry.weathers.push_back({read_u32(raw), read_u32(raw + 4), read_u32(raw + 8)});
    }
    return true;
}
} // namespace

TESRegion::TESRegion(RegionFields fields)
    : editorId_(std::move(fields.editorId)), color_(fields.color), worldspace_(fields.worldspace),
      bounds_(fields.bounds), weatherChance_(fields.weatherChance), areas_(std::move(fields.areas)),
      dataEntries_(std::move(fields.dataEntries))
{
    set_form_type(kFormType);
}

const RegionWeather* TESRegion::primary_weather() const noexcept
{
    // UpdateWeather takes the weather data entry (type 3) and stores GetWeatherTypes()'s first weather.
    for (const auto& entry : dataEntries_)
    {
        if (entry.type == static_cast<std::uint32_t>(RegionDataType::weather) && !entry.weathers.empty())
            return &entry.weathers.front();
    }
    return nullptr;
}

RegionFields decode_region(const std::uint8_t* payload, std::size_t size)
{
    RegionFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // RPLI opens an area; the following RPLD chunks append to it. A pointer into result.areas is re-taken at every
    // RPLI, so vector reallocation cannot strand it.
    RegionArea* area = nullptr;
    // RDAT opens a data run; every recognised region-data subrecord after it attaches to that entry.
    RegionDataEntry* dataEntry = nullptr;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;
        const std::size_t chunk = field.payloadSize;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, chunk);
        }
        else if (tag == "RCLR")
        {
            // Map colour, four bytes. Load's decompiled switch omits it, but retail REGN records all carry it and
            // xEdit marks it required; only the first four bytes are read from a longer chunk.
            if (!require_size(result, "RCLR", chunk, RegionFields::kColorBytes))
                return result;
            result.color.red = data[0];
            result.color.green = data[1];
            result.color.blue = data[2];
            result.color.unused = data[3];
            result.color.present = true;
        }
        else if (tag == "WNAM")
        {
            // GetChunkData(&worldID); TESRegion stores the TESWorldSpace FormID and resolves it in InitItem.
            if (!require_size(result, "WNAM", chunk, RegionFields::kWorldspaceBytes))
                return result;
            result.worldspace = read_u32(data);
        }
        else if (tag == "OBND")
        {
            // TESForm::readOBNDSubRecord -> TESBoundObject::LoadBoundData reads exactly 12 bytes.
            if (!require_size(result, "OBND", chunk, RegionFields::kBoundsBytes))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "RPLI")
        {
            // The 4-byte edge fall-off both opens the list and sets RegionPointList::m_uiDistanceInsideAtMax.
            if (!require_size(result, "RPLI", chunk, RegionFields::kEdgeFalloffBytes))
                return result;
            RegionArea next;
            next.edgeFalloff = read_u32(data);
            result.areas.push_back(std::move(next));
            area = &result.areas.back();
        }
        else if (tag == "RPLD")
        {
            // RPLD without an open RPLI is ignored, exactly as Load guards `if (loadState.pointList)`.
            if (!area)
                continue;
            if (chunk % RegionFields::kPointBytes != 0)
            {
                result.error = "REGN RPLD is not a whole number of 8-byte points";
                return result;
            }
            area->payload.insert(area->payload.end(), data, data + chunk);
            for (std::size_t offset = 0; offset < chunk; offset += RegionFields::kPointBytes)
                add_point(*area, read_f32(data + offset), read_f32(data + offset + 4));
        }
        else if (tag == "RDAT")
        {
            // RegionDataEntry: uint32 id, uint8 override, uint8 priority, uint16 unused. Only the first eight bytes
            // are read; ApplyEntry clamps an out-of-range priority and keeps the constructor's 50.
            if (!require_size(result, "RDAT", chunk, RegionFields::kDataHeaderBytes))
                return result;
            RegionDataEntry entry;
            entry.type = read_u32(data);
            entry.override = data[4];
            entry.priority = static_cast<std::uint8_t>(
                data[5] <= 100 ? data[5] : RegionFields::kDefaultPriority);
            result.dataEntries.push_back(std::move(entry));
            dataEntry = &result.dataEntries.back();
        }
        else if (is_region_data_subrecord(tag))
        {
            // A region-data subrecord without a preceding RDAT has no owner; the reference's last-loaded pointer is
            // null or stale, so the chunk is dropped.
            if (!dataEntry)
                continue;
            RegionDataSubrecord stored;
            std::memcpy(stored.tag.data(), field.type.data(), stored.tag.size());
            stored.payload.assign(data, data + chunk);
            dataEntry->subrecords.push_back(std::move(stored));

            if (tag == "RDWT")
            {
                if (!decode_weather_list(result, *dataEntry, data, chunk))
                    return result;
            }
            else if (tag == "RDMP")
            {
                dataEntry->mapName = read_c_string(data, chunk);
            }
            // RDOT/RDGS/RDSD/RDSB/RDSI/RDMD/RDID/RDLN/ICON remain raw until their consumers are ported.
        }
        // Everything else is skipped, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_region_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_region(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESRegion(std::move(fields));
}

void register_region_form()
{
    register_form_constructor(55, sizeof(TESRegion), &construct_region_record);
}
