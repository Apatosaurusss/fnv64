#include "form_factory.hpp"
#include "tes_music_type.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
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

std::vector<std::uint8_t> f32(float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    std::vector<std::uint8_t> data;
    put_u32(data, bits);
    return data;
}

float f32_from_bits(std::uint32_t bits)
{
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> data;
    for (const auto value : {-1, -2, -3, 10, 20, 30})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}
} // namespace

TEST_CASE(decode_music_type_reads_edid_fnam_and_anam)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("DefaultMusic"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "FNAM", text("music\\theme.mp3"));
    put_tag(payload, "ANAM", f32(3.5f));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));

    const auto fields = decode_music_type(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("DefaultMusic"));
    CHECK_EQ(fields.soundFile, std::string("music\\theme.mp3"));
    CHECK_EQ(fields.attenuation, 3.5f);
}

TEST_CASE(decode_music_type_defaults_without_the_record_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(3, 0));

    const auto fields = decode_music_type(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.soundFile.empty());
    // The reference constructor starts from runtimeFloatSettingDefault313; a fresh MUSC does not loop or attenuate.
    CHECK_EQ(fields.attenuation, 0.0f);
}

TEST_CASE(decode_music_type_zero_fills_a_short_anam)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "ANAM", std::vector<std::uint8_t>{0x00, 0x00, 0x80});
        const auto fields = decode_music_type(payload.data(), payload.size());
        CHECK(fields.error.empty());
        // Little-endian 0x00800000: the missing fourth byte stays zero.
        CHECK_EQ(fields.attenuation, f32_from_bits(0x00800000u));
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "ANAM", std::vector<std::uint8_t>{});
        const auto fields = decode_music_type(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.attenuation, 0.0f);
    }
}

TEST_CASE(decode_music_type_rejects_a_short_obnd)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));

    const auto fields = decode_music_type(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);
}

// FNV's MUSC switch has no flags/duration case: those words belong to MediaSet (PNAM/DNAM/ENAM) and are skipped as
// unknown rather than given a width here.
TEST_CASE(decode_music_type_skips_media_set_flag_and_time_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "PNAM", std::vector<std::uint8_t>{0x3f});
    put_tag(payload, "DNAM", f32(1.0f));
    put_tag(payload, "ENAM", f32(2.0f));
    put_tag(payload, "FNAM", text("music\\battle.mp3"));
    put_tag(payload, "ANAM", f32(1.25f));

    const auto fields = decode_music_type(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.soundFile, std::string("music\\battle.mp3"));
    CHECK_EQ(fields.attenuation, 1.25f);
}

TEST_CASE(music_type_constructs_through_the_factory)
{
    register_music_type_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("DefaultMusic"));
    put_tag(payload, "FNAM", text("music\\theme.mp3"));
    put_tag(payload, "ANAM", f32(2.5f));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(102, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 102u);

    auto* music = static_cast<BGSMusicType*>(form);
    CHECK_EQ(music->editor_id(), std::string("DefaultMusic"));
    CHECK_EQ(music->sound_file(), std::string("music\\theme.mp3"));
    CHECK_EQ(music->attenuation(), 2.5f);
    CHECK(music->looping());
    form->~FormBase();
}

TEST_CASE(music_type_factory_refuses_a_malformed_record)
{
    register_music_type_form();

    // FNAM declares 10 bytes but only 3 are present: broken framing, not a short fixed chunk.
    std::vector<std::uint8_t> payload;
    const char tag[4] = {'F', 'N', 'A', 'M'};
    payload.insert(payload.end(), tag, tag + 4);
    put_u16(payload, 10);
    const char bytes[3] = {'a', 'b', 'c'};
    payload.insert(payload.end(), bytes, bytes + 3);

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(102, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
