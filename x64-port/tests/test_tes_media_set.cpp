#include "form_factory.hpp"
#include "tes_media_set.hpp"
#include "test_support.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

std::vector<std::uint8_t> u32(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

std::vector<std::uint8_t> f32(float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return u32(bits);
}
} // namespace

TEST_CASE(decode_media_set_reads_every_record_field)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TestMediaSet"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0x5a));
    put_tag(payload, "FULL", text("Test Media Set"));
    put_tag(payload, "NAM1", u32(1));   // LAYER_LOCATION

    put_tag(payload, "NAM2", text("loc\\test\\one.mp3"));
    put_tag(payload, "NAM3", text("loc\\test\\two.mp3"));
    put_tag(payload, "NAM4", text("loc\\test\\three.mp3"));
    put_tag(payload, "NAM5", text("loc\\test\\four.mp3"));
    put_tag(payload, "NAM6", text("loc\\test\\five.mp3"));
    put_tag(payload, "NAM7", text("loc\\test\\six.mp3"));

    put_tag(payload, "NAM8", f32(1.0f));
    put_tag(payload, "NAM9", f32(2.0f));
    put_tag(payload, "NAM0", f32(3.0f));
    put_tag(payload, "ANAM", f32(4.0f));
    put_tag(payload, "BNAM", f32(5.0f));
    put_tag(payload, "CNAM", f32(6.0f));

    put_tag(payload, "JNAM", f32(10.0f));
    put_tag(payload, "KNAM", f32(20.0f));
    put_tag(payload, "LNAM", f32(30.0f));
    put_tag(payload, "MNAM", f32(40.0f));
    put_tag(payload, "NNAM", f32(50.0f));
    put_tag(payload, "ONAM", f32(60.0f));

    put_tag(payload, "PNAM", std::vector<std::uint8_t>{0x2a});
    put_tag(payload, "DNAM", f32(1.5f));
    put_tag(payload, "ENAM", f32(2.5f));
    put_tag(payload, "FNAM", f32(3.5f));
    put_tag(payload, "GNAM", f32(4.5f));

    // The two sound links, in retail file order.
    put_tag(payload, "HNAM", u32(0x0000a001));
    put_tag(payload, "INAM", u32(0x0000a002));

    // Retail records end with an empty DATA chunk; the switch has no DATA case, so it must be ignored.
    put_tag(payload, "DATA", std::vector<std::uint8_t>{});
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));

    const auto fields = decode_media_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("TestMediaSet"));
    CHECK_EQ(fields.fullName, std::string("Test Media Set"));
    CHECK(fields.type == MediaSetType::LayerLocation);
    CHECK_EQ(fields.enableFlags, 0x2au);
    CHECK_EQ(fields.floatOne, 1.5f);
    CHECK_EQ(fields.floatTwo, 2.5f);
    CHECK_EQ(fields.floatThree, 3.5f);
    CHECK_EQ(fields.floatFour, 4.5f);
    CHECK_EQ(fields.sounds[0], 0x0000a001u);
    CHECK_EQ(fields.sounds[1], 0x0000a002u);

    const std::array<std::string, MediaSet::kLayerCount> expectedNames = {
        "Data\\Music\\loc\\test\\one.mp3",   "Data\\Music\\loc\\test\\two.mp3",
        "Data\\Music\\loc\\test\\three.mp3", "Data\\Music\\loc\\test\\four.mp3",
        "Data\\Music\\loc\\test\\five.mp3",  "Data\\Music\\loc\\test\\six.mp3"};
    for (std::size_t index = 0; index < MediaSet::kLayerCount; ++index)
    {
        CHECK_EQ(fields.layers[index].name, expectedNames[index]);
        CHECK_EQ(fields.layers[index].attenuation, static_cast<float>(index + 1));
        CHECK_EQ(fields.layers[index].percent, static_cast<float>((index + 1) * 10));
    }
}

TEST_CASE(decode_media_set_defaults_match_the_constructor)
{
    const auto fields = decode_media_set(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.fullName.empty());
    CHECK(fields.type == MediaSetType::Unset);
    CHECK_EQ(fields.enableFlags, 0u);
    CHECK_EQ(fields.floatOne, 0.0f);
    CHECK_EQ(fields.floatTwo, 0.0f);
    CHECK_EQ(fields.floatThree, 0.0f);
    CHECK_EQ(fields.floatFour, 0.0f);
    CHECK_EQ(fields.sounds[0], 0u);
    CHECK_EQ(fields.sounds[1], 0u);
    for (const auto& layer : fields.layers)
    {
        CHECK(layer.name.empty());
        CHECK_EQ(layer.attenuation, 0.0f);   // runtimeFloatSettingDefault313 is not recovered
        CHECK_EQ(layer.percent, 100.0f);     // MediaSetEntry::Reset
    }

    MediaSet form;
    CHECK_EQ(form.form_type(), 111u);
    CHECK(form.editor_id().empty());
    CHECK(form.full_name().empty());
    CHECK(form.type() == MediaSetType::Unset);
    CHECK_EQ(form.layers().size(), MediaSet::kLayerCount);
    CHECK_EQ(form.enable_flags(), 0u);
    CHECK_EQ(form.sound_one(), 0u);
    CHECK_EQ(form.sound_two(), 0u);
}

TEST_CASE(decode_media_set_zero_fills_short_fixed_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "NAM1", std::vector<std::uint8_t>{0x02, 0x01});             // 0x00000102
    put_tag(payload, "NAM8", std::vector<std::uint8_t>{0x00, 0x00, 0x00, 0x40}); // 0x40000000 = 2.0f
    put_tag(payload, "NAM9", std::vector<std::uint8_t>{});                       // 0.0f
    put_tag(payload, "JNAM", std::vector<std::uint8_t>{0x00, 0x00});             // 0.0f
    put_tag(payload, "PNAM", std::vector<std::uint8_t>{});                       // 0
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{0x00});                   // 0.0f
    put_tag(payload, "HNAM", std::vector<std::uint8_t>{0x34});                   // 0x00000034
    put_tag(payload, "INAM", std::vector<std::uint8_t>{0x78, 0x56});             // 0x00005678

    const auto fields = decode_media_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(static_cast<std::int32_t>(fields.type), 0x00000102);
    CHECK_EQ(fields.layers[0].attenuation, 2.0f);
    CHECK_EQ(fields.layers[1].attenuation, 0.0f);
    CHECK_EQ(fields.layers[0].percent, 0.0f);
    CHECK_EQ(fields.enableFlags, 0u);
    CHECK_EQ(fields.floatOne, 0.0f);
    CHECK_EQ(fields.sounds[0], 0x34u);
    CHECK_EQ(fields.sounds[1], 0x5678u);
}

TEST_CASE(decode_media_set_keeps_empty_layer_names_empty)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "NAM2", std::vector<std::uint8_t>{});
    put_tag(payload, "NAM3", text("only-one.mp3"));

    const auto fields = decode_media_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.layers[0].name.empty());
    CHECK_EQ(fields.layers[1].name, std::string("Data\\Music\\only-one.mp3"));
    CHECK(fields.layers[2].name.empty());
}

TEST_CASE(decode_media_set_preserves_sound_link_slots)
{
    // INAM before HNAM: the switch assigns by tag, so the two slots keep their reference meaning rather than
    // depending on the order the chunks happen to appear in.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "INAM", u32(0x0000b002));
    put_tag(payload, "HNAM", u32(0x0000b001));
    put_tag(payload, "HNAM", u32(0x0000b003));   // a later duplicate replaces the earlier link

    const auto fields = decode_media_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.sounds[0], 0x0000b003u);
    CHECK_EQ(fields.sounds[1], 0x0000b002u);
}

TEST_CASE(decode_media_set_ignores_unhandled_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(3, 0));   // accepted and dropped, no owner on MSET
    put_tag(payload, "DATA", std::vector<std::uint8_t>(8, 0x7f)); // no DATA case in MediaSet::Load
    put_tag(payload, "MODL", text("ignored.nif"));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(2, 0));

    const auto fields = decode_media_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.type == MediaSetType::Unset);
    CHECK(fields.layers[0].name.empty());
    CHECK_EQ(fields.layers[0].percent, 100.0f);
    CHECK_EQ(fields.enableFlags, 0u);
}

TEST_CASE(decode_media_set_rejects_broken_framing)
{
    // NAM8 declares ten bytes but only three are present: broken framing, not a short fixed chunk.
    std::vector<std::uint8_t> payload;
    const char tag[4] = {'N', 'A', 'M', '8'};
    payload.insert(payload.end(), tag, tag + 4);
    put_u16(payload, 10);
    const std::uint8_t bytes[3] = {0x00, 0x00, 0x40};
    payload.insert(payload.end(), bytes, bytes + 3);

    const auto fields = decode_media_set(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("bounds") != std::string::npos);
}

TEST_CASE(media_set_constructs_through_the_factory)
{
    register_media_set_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryMediaSet"));
    put_tag(payload, "NAM1", u32(3));   // INCIDENTAL
    put_tag(payload, "NAM2", text("inc\\factory.mp3"));
    put_tag(payload, "NAM8", f32(2.0f));
    put_tag(payload, "JNAM", f32(75.0f));
    put_tag(payload, "PNAM", std::vector<std::uint8_t>{0x03});
    put_tag(payload, "HNAM", u32(0x0000c001));
    put_tag(payload, "INAM", u32(0x0000c002));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(111, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 111u);

    auto* mediaSet = static_cast<MediaSet*>(form);
    CHECK_EQ(mediaSet->editor_id(), std::string("FactoryMediaSet"));
    CHECK(mediaSet->type() == MediaSetType::Incidental);
    CHECK_EQ(mediaSet->layer(0).name, std::string("Data\\Music\\inc\\factory.mp3"));
    CHECK_EQ(mediaSet->layer(0).attenuation, 2.0f);
    CHECK_EQ(mediaSet->layer(0).percent, 75.0f);
    CHECK_EQ(mediaSet->enable_flags(), 3u);
    CHECK_EQ(mediaSet->sound_one(), 0x0000c001u);
    CHECK_EQ(mediaSet->sound_two(), 0x0000c002u);
    form->~FormBase();
}

TEST_CASE(media_set_factory_refuses_a_malformed_record)
{
    register_media_set_form();

    std::vector<std::uint8_t> payload;
    const char tag[4] = {'E', 'D', 'I', 'D'};
    payload.insert(payload.end(), tag, tag + 4);
    put_u16(payload, 9);
    const std::uint8_t bytes[2] = {'a', 'b'};
    payload.insert(payload.end(), bytes, bytes + 2);

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(111, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
