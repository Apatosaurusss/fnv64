#include "form_factory.hpp"
#include "tes_talking_activator.hpp"
#include "test_support.hpp"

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

std::vector<std::uint8_t> form_id(std::uint32_t id)
{
    std::vector<std::uint8_t> data;
    put_u32(data, id);
    return data;
}

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}
} // namespace

TEST_CASE(decode_talking_activator_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RadioStation"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "MODL", text("activators\\radio.nif"));
    put_tag(payload, "FULL", text("Radio Station"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "SNAM", form_id(0x00012346));
    put_tag(payload, "INAM", form_id(0x00012347));
    put_tag(payload, "VNAM", form_id(0x00012348));

    const auto fields = decode_talking_activator(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("RadioStation"));
    CHECK_EQ(fields.model, std::string("activators\\radio.nif"));
    CHECK_EQ(fields.fullName, std::string("Radio Station"));
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.loopingSound, 0x00012346u);
    CHECK_EQ(fields.radioTemplate, 0x00012347u);
    CHECK_EQ(fields.voiceType, 0x00012348u);
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[2], 30);
}

TEST_CASE(decode_talking_activator_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_talking_activator(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.loopingSound, 0u);
    CHECK_EQ(fields.radioTemplate, 0u);
    CHECK_EQ(fields.voiceType, 0u);
    CHECK_EQ(fields.bounds.present, false);
}

TEST_CASE(decode_talking_activator_zero_fills_a_short_form_id)
{
    // GetChunkData keeps the bytes a short chunk holds in a zeroed word: SNAM 0x2346, INAM empty, VNAM 0x99.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SNAM", std::vector<std::uint8_t>{0x46, 0x23});
    put_tag(payload, "INAM", std::vector<std::uint8_t>{});
    put_tag(payload, "VNAM", std::vector<std::uint8_t>{0x99});

    const auto fields = decode_talking_activator(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.loopingSound, 0x00002346u);
    CHECK_EQ(fields.radioTemplate, 0u);
    CHECK_EQ(fields.voiceType, 0x00000099u);
}

TEST_CASE(decode_talking_activator_ignores_the_acti_only_tags)
{
    // WNAM, RNAM and XATO belong to TESObjectACTI; BGSTalkingActivator::Load has no case for them. MODS is model data.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "WNAM", form_id(0x00012349));
    put_tag(payload, "RNAM", form_id(0x0001234a));
    put_tag(payload, "XATO", text("Activate"));
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0, 0, 0, 0});
    put_tag(payload, "DEST", form_id(0x0001234b));
    put_tag(payload, "DSTD", std::vector<std::uint8_t>(8, 0));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{1, 2, 3});
    put_tag(payload, "MODL", text("activators\\keep.nif"));

    const auto fields = decode_talking_activator(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("activators\\keep.nif"));
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.loopingSound, 0u);
    CHECK_EQ(fields.radioTemplate, 0u);
    CHECK_EQ(fields.voiceType, 0u);
}

TEST_CASE(decode_talking_activator_rejects_short_obnd_and_broken_framing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));

    auto fields = decode_talking_activator(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);

    // The SNAM header claims an eight-byte payload but only two bytes follow it.
    payload.clear();
    const std::uint8_t truncated[] = {'S', 'N', 'A', 'M', 0x08, 0x00, 0x01, 0x02};
    fields = decode_talking_activator(truncated, sizeof(truncated));
    CHECK(!fields.error.empty());
}

TEST_CASE(talking_activator_constructs_through_the_factory)
{
    register_talking_activator_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RadioStation"));
    put_tag(payload, "MODL", text("activators\\radio.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "SNAM", form_id(0x00012346));
    put_tag(payload, "INAM", form_id(0x00012347));
    put_tag(payload, "VNAM", form_id(0x00012348));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(22, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 22u);

    auto* tact = static_cast<BGSTalkingActivator*>(form);
    CHECK_EQ(tact->model(), std::string("activators\\radio.nif"));
    CHECK_EQ(tact->script(), 0x00012345u);
    CHECK_EQ(tact->looping_sound(), 0x00012346u);
    CHECK_EQ(tact->radio_template(), 0x00012347u);
    CHECK_EQ(tact->voice_type(), 0x00012348u);
    form->~FormBase();
}
