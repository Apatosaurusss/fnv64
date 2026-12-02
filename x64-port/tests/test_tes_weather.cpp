#include "form_factory.hpp"
#include "tes_weather.hpp"
#include "test_support.hpp"

#include <cmath>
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

std::vector<std::uint8_t> form_id(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

void set_u32(std::vector<std::uint8_t>& data, std::size_t offset, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        data[offset + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(value >> (i * 8));
}

void set_f32(std::vector<std::uint8_t>& data, std::size_t offset, float value)
{
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    set_u32(data, offset, bits);
}

bool approx(float actual, float expected)
{
    return std::fabs(actual - expected) < 1e-6f;
}
} // namespace

TEST_CASE(decode_weather_reads_the_colour_blocks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ClearWeather"));

    // NAM0: 10 types x 6 times. Index 0 is Sky-Upper, 1 is Day; index 8 is Horizon, 5 is Midnight.
    auto colours = std::vector<std::uint8_t>(WeatherFields::kColourBytes, 0);
    set_u32(colours, (0 * 6 + 1) * 4, 0x00332211);
    set_u32(colours, (8 * 6 + 5) * 4, 0x00aabbcc);
    put_tag(payload, "NAM0", colours);

    // PNAM: 4 cloud layers x 6 times.
    auto cloudColours = std::vector<std::uint8_t>(WeatherFields::kCloudColourBytes, 0);
    set_u32(cloudColours, (0 * 6 + 0) * 4, 0x00445566);
    set_u32(cloudColours, (3 * 6 + 5) * 4, 0x00778899);
    put_tag(payload, "PNAM", cloudColours);

    const auto fields = decode_weather(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("ClearWeather"));

    CHECK_EQ(fields.colours[0][1].red(), 0x11u);
    CHECK_EQ(fields.colours[0][1].green(), 0x22u);
    CHECK_EQ(fields.colours[0][1].blue(), 0x33u);
    CHECK_EQ(fields.colours[0][1].alpha(), 0x00u);
    CHECK_EQ(fields.colours[8][5].red(), 0xccu);
    CHECK_EQ(fields.colours[8][5].green(), 0xbbu);
    CHECK_EQ(fields.colours[8][5].blue(), 0xaau);

    CHECK_EQ(fields.cloudColours[0][0].red(), 0x66u);
    CHECK_EQ(fields.cloudColours[0][0].green(), 0x55u);
    CHECK_EQ(fields.cloudColours[0][0].blue(), 0x44u);
    CHECK_EQ(fields.cloudColours[3][5].red(), 0x99u);
    CHECK_EQ(fields.cloudColours[3][5].green(), 0x88u);
    CHECK_EQ(fields.cloudColours[3][5].blue(), 0x77u);

    // A 160-byte NAM0 and a 64-byte PNAM are the legacy shapes: the extra times keep their zero defaults.
    std::vector<std::uint8_t> legacy;
    auto legacyColours = std::vector<std::uint8_t>(WeatherFields::kLegacyColourBytes, 0);
    set_u32(legacyColours, (7 * 4 + 3) * 4, 0x00010203);
    put_tag(legacy, "NAM0", legacyColours);
    auto legacyClouds = std::vector<std::uint8_t>(WeatherFields::kLegacyCloudColourBytes, 0);
    set_u32(legacyClouds, (2 * 4 + 2) * 4, 0x00040506);
    put_tag(legacy, "PNAM", legacyClouds);

    const auto legacyFields = decode_weather(legacy.data(), legacy.size());
    CHECK(legacyFields.error.empty());
    CHECK_EQ(legacyFields.colours[7][3].red(), 0x03u);
    CHECK_EQ(legacyFields.colours[7][4].value, 0u);
    CHECK_EQ(legacyFields.cloudColours[2][2].green(), 0x05u);
    CHECK_EQ(legacyFields.cloudColours[2][4].value, 0u);
}

TEST_CASE(decode_weather_reads_fog_hdr_and_weather_data)
{
    std::vector<std::uint8_t> payload;

    auto fog = std::vector<std::uint8_t>(WeatherFields::kFogBytes, 0);
    set_f32(fog, 0, 100.0f);   // Day - Near
    set_f32(fog, 4, 5000.0f);  // Day - Far
    set_f32(fog, 8, 50.0f);    // Night - Near
    set_f32(fog, 12, 4000.0f); // Night - Far
    set_f32(fog, 16, 1.25f);   // Day - Power
    set_f32(fog, 20, 0.75f);   // Night - Power
    put_tag(payload, "FNAM", fog);

    auto hdr = std::vector<std::uint8_t>(WeatherFields::kHdrBytes, 0);
    set_f32(hdr, 0, 1.5f);
    set_f32(hdr, 7 * 4, 4.5f);
    set_f32(hdr, 13 * 4, 8.0f);
    put_tag(payload, "HNAM", hdr);

    std::vector<std::uint8_t> data(WeatherData::kWireSize, 0);
    data[0] = 0x11;  // wind speed
    data[11] = 2;    // Weather Classification: Cloudy
    data[12] = 0xaa; // lightning red
    data[13] = 0xbb;
    data[14] = 0xcc;
    put_tag(payload, "DATA", data);

    const auto fields = decode_weather(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(approx(fields.fogDistances[0], 100.0f));
    CHECK(approx(fields.fogDistances[1], 5000.0f));
    CHECK(approx(fields.fogDistances[2], 50.0f));
    CHECK(approx(fields.fogDistances[3], 4000.0f));
    CHECK(approx(fields.fogDistances[4], 1.25f));
    CHECK(approx(fields.fogDistances[5], 0.75f));

    CHECK(approx(fields.hdr[0], 1.5f));
    CHECK(approx(fields.hdr[7], 4.5f));
    CHECK(approx(fields.hdr[13], 8.0f));

    CHECK_EQ(fields.data.windSpeed, 0x11u);
    CHECK_EQ(fields.data.classification, 2u);
    CHECK_EQ(fields.data.lightningRed, 0xaau);
    CHECK_EQ(fields.data.lightningGreen, 0xbbu);
    CHECK_EQ(fields.data.lightningBlue, 0xccu);
}

TEST_CASE(decode_weather_defaults_match_reset_form_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_weather(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.cloudLayerCount, 3);
    CHECK_EQ(fields.cloudLayerSpeed[0], 0u);
    CHECK_EQ(fields.cloudTextures[0], std::string());
    CHECK(fields.legacyCloudTexture.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.imageSpaceModifiers[0], 0u);
    CHECK_EQ(fields.imageSpaceModifiers[1], 0u);
    CHECK_EQ(fields.colours[0][0].value, 0u);
    CHECK_EQ(fields.cloudColours[0][0].value, 0u);
    CHECK_EQ(fields.fogDistances[0], 0.0f);
    CHECK_EQ(fields.fogDistances[1], 0.0f);
    CHECK_EQ(fields.fogDistances[2], 0.0f);
    CHECK_EQ(fields.fogDistances[3], 0.0f);
    CHECK_EQ(fields.fogDistances[4], 1.0f);
    CHECK_EQ(fields.fogDistances[5], 1.0f);
    CHECK_EQ(fields.hdr[0], 0.0f);
    CHECK_EQ(fields.data.classification, 0u);
    CHECK(fields.sounds.empty());

    TESWeather form;
    CHECK_EQ(form.form_type(), 53u);
    CHECK_EQ(form.cloud_layer_count(), 3);
    CHECK_EQ(form.fog_distances()[4], 1.0f);
    CHECK_EQ(form.classification(), 0u);
}

TEST_CASE(decode_weather_rejects_short_colour_blocks)
{
    std::vector<std::uint8_t> nam0;
    put_tag(nam0, "NAM0", std::vector<std::uint8_t>(WeatherFields::kColourBytes - 1, 0));
    const auto shortNam0 = decode_weather(nam0.data(), nam0.size());
    CHECK(!shortNam0.error.empty());
    CHECK(shortNam0.error.find("NAM0") != std::string::npos);

    std::vector<std::uint8_t> pnam;
    put_tag(pnam, "PNAM", std::vector<std::uint8_t>(WeatherFields::kCloudColourBytes - 1, 0));
    const auto shortPnam = decode_weather(pnam.data(), pnam.size());
    CHECK(!shortPnam.error.empty());
    CHECK(shortPnam.error.find("PNAM") != std::string::npos);

    std::vector<std::uint8_t> fnam;
    put_tag(fnam, "FNAM", std::vector<std::uint8_t>(WeatherFields::kLegacyFogBytes - 1, 0));
    const auto shortFnam = decode_weather(fnam.data(), fnam.size());
    CHECK(!shortFnam.error.empty());
    CHECK(shortFnam.error.find("FNAM") != std::string::npos);

    std::vector<std::uint8_t> hnam;
    put_tag(hnam, "HNAM", std::vector<std::uint8_t>(WeatherFields::kHdrBytes - 1, 0));
    const auto shortHnam = decode_weather(hnam.data(), hnam.size());
    CHECK(!shortHnam.error.empty());
    CHECK(shortHnam.error.find("HNAM") != std::string::npos);
}

TEST_CASE(weather_constructs_through_the_factory)
{
    register_weather_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("WastelandClear"));
    put_tag(payload, "DA00", form_id(0x11223344));
    put_tag(payload, "MNAM", form_id(0x55667788)); // aliases DA01
    put_tag(payload, "DNAM", text("Sky\\CloudUpper.dds"));
    put_tag(payload, "CNAM", text("Sky\\CloudHorizon.dds"));
    put_tag(payload, "ANAM", text("Sky\\CloudLower.dds"));
    put_tag(payload, "BNAM", text("Sky\\CloudFourth.dds"));
    put_tag(payload, "ENAM", text("Sky\\CloudLegacy.dds"));
    put_tag(payload, "MODL", text("Weather\\Rain.nif"));

    auto lnam = form_id(4);
    put_tag(payload, "LNAM", lnam);
    std::vector<std::uint8_t> onam{0x33, 0x00, 0x00, 0x00};
    put_tag(payload, "ONAM", onam);

    auto cloudColours = std::vector<std::uint8_t>(WeatherFields::kCloudColourBytes, 0);
    set_u32(cloudColours, (1 * 6 + 2) * 4, 0x000a0b0c);
    put_tag(payload, "PNAM", cloudColours);

    auto colours = std::vector<std::uint8_t>(WeatherFields::kColourBytes, 0);
    set_u32(colours, (4 * 6 + 3) * 4, 0x00203040);
    put_tag(payload, "NAM0", colours);

    auto fog = std::vector<std::uint8_t>(WeatherFields::kFogBytes, 0);
    set_f32(fog, 0, 27852.8f);
    set_f32(fog, 1 * 4, 163840.0f);
    set_f32(fog, 4 * 4, 1.0f);
    set_f32(fog, 5 * 4, 1.0f);
    put_tag(payload, "FNAM", fog);

    auto hdr = std::vector<std::uint8_t>(WeatherFields::kHdrBytes, 0);
    set_f32(hdr, 2 * 4, 3.5f);
    put_tag(payload, "HNAM", hdr);

    std::vector<std::uint8_t> data(WeatherData::kWireSize, 0);
    data[0] = 0x22;
    data[11] = 1; // Pleasant
    put_tag(payload, "DATA", data);

    std::vector<std::uint8_t> snam;
    put_u32(snam, 0x0a0b0c0d);
    put_u32(snam, 7);
    put_tag(payload, "SNAM", snam);

    alignas(FormBase) unsigned char memory[4096] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(53, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 53u);

    auto* weather = static_cast<TESWeather*>(form);
    CHECK_EQ(weather->editor_id(), std::string("WastelandClear"));
    CHECK_EQ(weather->image_space_modifier(0), 0x11223344u);
    CHECK_EQ(weather->image_space_modifier(1), 0x55667788u);
    CHECK_EQ(weather->cloud_texture(0), std::string("Sky\\CloudUpper.dds"));
    CHECK_EQ(weather->cloud_texture(1), std::string("Sky\\CloudHorizon.dds"));
    CHECK_EQ(weather->cloud_texture(2), std::string("Sky\\CloudLower.dds"));
    CHECK_EQ(weather->cloud_texture(3), std::string("Sky\\CloudFourth.dds"));
    CHECK_EQ(weather->legacy_cloud_texture(), std::string("Sky\\CloudLegacy.dds"));
    CHECK_EQ(weather->model(), std::string("Weather\\Rain.nif"));
    CHECK_EQ(weather->cloud_layer_count(), 4);
    CHECK_EQ(weather->cloud_layer_speed()[0], 0x33u);
    CHECK_EQ(weather->cloud_colours()[1][2].red(), 0x0cu);
    CHECK_EQ(weather->colours()[4][3].green(), 0x30u);
    CHECK(approx(weather->fog_distances()[0], 27852.8f));
    CHECK(approx(weather->fog_distances()[1], 163840.0f));
    CHECK(approx(weather->hdr_data()[2], 3.5f));
    CHECK_EQ(weather->data().windSpeed, 0x22u);
    CHECK_EQ(weather->classification(), 1u);
    CHECK_EQ(weather->sounds().size(), 1u);
    CHECK_EQ(weather->sounds()[0].formId, 0x0a0b0c0du);
    CHECK_EQ(weather->sounds()[0].type, 7u);
    form->~FormBase();
}
