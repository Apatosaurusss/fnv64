#include "form_factory.hpp"
#include "tes_climate.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_s16(std::vector<std::uint8_t>& out, std::int16_t value)
{
    const auto raw = static_cast<std::uint16_t>(value);
    out.push_back(static_cast<std::uint8_t>(raw & 0xff));
    out.push_back(static_cast<std::uint8_t>(raw >> 8));
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    const auto size = static_cast<std::uint16_t>(data.size());
    out.push_back(static_cast<std::uint8_t>(size & 0xff));
    out.push_back(static_cast<std::uint8_t>(size >> 8));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

std::vector<std::uint8_t> timing(std::uint8_t sunriseBegin, std::uint8_t sunriseEnd, std::uint8_t sunsetBegin,
                                 std::uint8_t sunsetEnd, std::uint8_t volatility, std::uint8_t moons)
{
    return {sunriseBegin, sunriseEnd, sunsetBegin, sunsetEnd, volatility, moons};
}
} // namespace

TEST_CASE(decode_climate_reads_the_timing_block_and_moons)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ClearClimate"));
    put_tag(payload, "TNAM", timing(36, 42, 108, 114, 0, 0x80 | 0x40 | 5));

    const auto fields = decode_climate(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("ClearClimate"));
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunriseBegin], 36);
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunriseEnd], 42);
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunsetBegin], 108);
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunsetEnd], 114);
    CHECK_EQ(fields.timeSettings[ClimateFields::kVolatility], 0);
    CHECK_EQ(fields.timeSettings[ClimateFields::kMoons], 0xc5);

    TESClimate climate(fields);
    CHECK_EQ(climate.sunrise_begin(), 36);
    CHECK_EQ(climate.sunrise_end(), 42);
    CHECK_EQ(climate.sunset_begin(), 108);
    CHECK_EQ(climate.sunset_end(), 114);
    CHECK_EQ(climate.trans_time(3), 114);
    CHECK_EQ(climate.trans_time(4), 0);   // GetTransTime only exposes 0..3
    CHECK(climate.uses_masser());
    CHECK(climate.uses_secunda());
    CHECK_EQ(climate.moon_phase_days(), 5);
    CHECK_EQ(climate.moons(), 0xc5);

    // The moon setters keep the other bits of the byte.
    climate.set_uses_secunda(false);
    climate.set_moon_phase_days(7);
    CHECK_EQ(climate.moons(), 0x87);
    climate.set_moon_phase_days(0xff);   // masked to the low six bits
    CHECK_EQ(climate.moon_phase_days(), 0x3f);
    CHECK_EQ(climate.moons(), 0xbf);
}

TEST_CASE(decode_climate_sorts_the_weather_list_by_descending_chance)
{
    std::vector<std::uint8_t> payload;

    std::vector<std::uint8_t> wlst;
    put_u32(wlst, 0x00000010);   // entry 0 weather
    put_u32(wlst, 25);           // entry 0 chance
    put_u32(wlst, 0);            // entry 0 no chance global
    put_u32(wlst, 0x00000020);   // entry 1 weather
    put_u32(wlst, 60);           // entry 1 chance
    put_u32(wlst, 0x00000030);   // entry 1 chance global
    put_u32(wlst, 0x00000040);   // entry 2 weather
    put_u32(wlst, 15);           // entry 2 chance
    put_u32(wlst, 0);            // entry 2 no chance global
    put_tag(payload, "WLST", wlst);

    const auto fields = decode_climate(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.weathers.size(), 3u);
    // CompareSecondElement orders by decreasing chance (0x00582be0), not file order.
    CHECK_EQ(fields.weathers[0].weather, 0x20u);
    CHECK_EQ(fields.weathers[0].chance, 60u);
    CHECK_EQ(fields.weathers[0].chanceVar, 0x30u);
    CHECK_EQ(fields.weathers[1].weather, 0x10u);
    CHECK_EQ(fields.weathers[1].chance, 25u);
    CHECK_EQ(fields.weathers[1].chanceVar, 0u);
    CHECK_EQ(fields.weathers[2].weather, 0x40u);
    CHECK_EQ(fields.weathers[2].chance, 15u);
    CHECK_EQ(fields.weathers[2].chanceVar, 0u);

    // A later non-empty WLST replaces the earlier list; a zero-length one changes nothing.
    std::vector<std::uint8_t> replacement;
    put_u32(replacement, 0x00000050);
    put_u32(replacement, 100);
    put_u32(replacement, 0);
    put_tag(payload, "WLST", replacement);
    put_tag(payload, "WLST", {});
    const auto replaced = decode_climate(payload.data(), payload.size());
    CHECK(replaced.error.empty());
    CHECK_EQ(replaced.weathers.size(), 1u);
    CHECK_EQ(replaced.weathers[0].weather, 0x50u);
    CHECK_EQ(replaced.weathers[0].chance, 100u);

    // A partial trailing entry cannot be expressed by the 12-byte array.
    std::vector<std::uint8_t> partial;
    put_tag(partial, "WLST", std::vector<std::uint8_t>(ClimateFields::kWeatherEntryBytes - 1, 0));
    const auto bad = decode_climate(partial.data(), partial.size());
    CHECK(!bad.error.empty());
    CHECK(bad.error.find("WLST") != std::string::npos);
}

TEST_CASE(decode_climate_defaults_match_reset_form_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_climate(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunriseBegin], 0);
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunriseEnd], 0);
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunsetBegin], 0);
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunsetEnd], 0);
    CHECK_EQ(fields.timeSettings[ClimateFields::kVolatility], 0);
    CHECK_EQ(fields.timeSettings[ClimateFields::kMoons], ClimateFields::kDefaultMoonPhaseDays);
    CHECK_EQ(fields.sunTextures[0], std::string());
    CHECK_EQ(fields.sunTextures[1], std::string());
    CHECK(fields.starsModel.empty());
    CHECK(fields.weathers.empty());
    CHECK(!fields.bounds.present);

    TESClimate climate;
    CHECK_EQ(climate.form_type(), 54u);
    CHECK_EQ(climate.moon_phase_days(), 3);
    CHECK(!climate.uses_masser());
    CHECK(!climate.uses_secunda());
    CHECK_EQ(climate.time_settings()[ClimateFields::kMoons], 3);
    CHECK_EQ(climate.weathers().size(), 0u);
    CHECK(climate.editor_id().empty());
    CHECK(climate.sun_texture(0).empty());
    CHECK(climate.sun_texture(2).empty());
}

TEST_CASE(decode_climate_rejects_short_fixed_size_chunks)
{
    std::vector<std::uint8_t> shortTiming;
    put_tag(shortTiming, "TNAM", std::vector<std::uint8_t>(ClimateFields::kTimeBytes - 1, 0));
    const auto timingFields = decode_climate(shortTiming.data(), shortTiming.size());
    CHECK(!timingFields.error.empty());
    CHECK(timingFields.error.find("TNAM") != std::string::npos);

    std::vector<std::uint8_t> shortBounds;
    put_tag(shortBounds, "OBND", std::vector<std::uint8_t>(11, 0));
    const auto boundsFields = decode_climate(shortBounds.data(), shortBounds.size());
    CHECK(!boundsFields.error.empty());
    CHECK(boundsFields.error.find("OBND") != std::string::npos);

    // A longer timing block is legal: only the first six bytes are read.
    std::vector<std::uint8_t> longTiming = timing(1, 2, 3, 4, 5, 6);
    longTiming.push_back(0xee);
    std::vector<std::uint8_t> payload;
    put_tag(payload, "TNAM", longTiming);
    const auto fields = decode_climate(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.timeSettings[ClimateFields::kSunsetEnd], 4);
    CHECK_EQ(fields.timeSettings[ClimateFields::kMoons], 6);
}

TEST_CASE(climate_constructs_through_the_factory)
{
    register_climate_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NevadaClimate"));

    std::vector<std::uint8_t> obnd;
    put_s16(obnd, -1);
    put_s16(obnd, -2);
    put_s16(obnd, -3);
    put_s16(obnd, 4);
    put_s16(obnd, 5);
    put_s16(obnd, 6);
    put_tag(payload, "OBND", obnd);

    std::vector<std::uint8_t> wlst;
    put_u32(wlst, 0x0000abcd);
    put_u32(wlst, 70);
    put_u32(wlst, 0);
    put_u32(wlst, 0x0000abce);
    put_u32(wlst, 30);
    put_u32(wlst, 0x0000abcf);
    put_tag(payload, "WLST", wlst);

    put_tag(payload, "FNAM", text("\\Sky\\Sun.dds"));
    put_tag(payload, "GNAM", text("Sky\\SunGlare.dds"));
    put_tag(payload, "MODL", text("Sky\\Stars.nif"));
    put_tag(payload, "TNAM", timing(36, 42, 108, 114, 0, 0x80 | 0x40 | 3));
    put_tag(payload, "HNAM", std::vector<std::uint8_t>(4, 0x7f));   // no reader in Load
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(3, 0x55));   // unknown

    alignas(FormBase) unsigned char memory[4096] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(54, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 54u);

    auto* climate = static_cast<TESClimate*>(form);
    CHECK_EQ(climate->editor_id(), std::string("NevadaClimate"));
    CHECK(climate->bounds().present);
    CHECK_EQ(climate->bounds().min[1], -2);
    CHECK_EQ(climate->bounds().max[2], 6);
    CHECK_EQ(climate->weathers().size(), 2u);
    CHECK_EQ(climate->weathers()[0].weather, 0x0000abcd);
    CHECK_EQ(climate->weathers()[0].chance, 70u);
    CHECK_EQ(climate->weathers()[1].weather, 0x0000abce);
    CHECK_EQ(climate->weathers()[1].chance, 30u);
    CHECK_EQ(climate->weathers()[1].chanceVar, 0x0000abcf);
    CHECK_EQ(climate->sun_texture(0), std::string("Sky\\Sun.dds"));
    CHECK_EQ(climate->sun_texture(1), std::string("Sky\\SunGlare.dds"));
    CHECK_EQ(climate->stars_model(), std::string("Sky\\Stars.nif"));
    CHECK_EQ(climate->sunrise_begin(), 36);
    CHECK_EQ(climate->sunset_end(), 114);
    CHECK(climate->uses_masser());
    CHECK(climate->uses_secunda());
    CHECK_EQ(climate->moon_phase_days(), 3);
    form->~FormBase();
}
