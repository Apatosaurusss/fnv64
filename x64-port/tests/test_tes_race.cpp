#include "form_factory.hpp"
#include "tes_race.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <initializer_list>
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
    for (int index = 0; index < 4; ++index)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * index)) & 0xff));
}

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32(out, bits);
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

std::vector<std::uint8_t> form_ids(std::initializer_list<std::uint32_t> ids)
{
    std::vector<std::uint8_t> data;
    for (const auto id : ids)
        put_u32(data, id);
    return data;
}

std::vector<std::uint8_t> part(std::uint32_t index)
{
    return form_id(index);
}

// The 36-byte RaceDefinitionData shape: seven skill pairs, two pad bytes, four floats and the flag word.
std::vector<std::uint8_t> race_data(std::uint32_t flags, float maleHeight, float femaleHeight, float maleWeight,
                                    float femaleWeight)
{
    std::vector<std::uint8_t> data;
    for (int index = 0; index < 7; ++index)
    {
        data.push_back(static_cast<std::uint8_t>(index));     // skill
        data.push_back(static_cast<std::uint8_t>(index + 2)); // bonus
    }
    data.push_back(0); // +0x0e, unused
    data.push_back(0);
    put_f32(data, maleHeight);
    put_f32(data, femaleHeight);
    put_f32(data, maleWeight);
    put_f32(data, femaleWeight);
    put_u32(data, flags);
    return data;
}
} // namespace

TEST_CASE(decode_race_reads_data_flags_and_floats)
{
    const auto wire = race_data(0x00000005u, 1.05f, 0.95f, 1.1f, 0.9f);
    CHECK_EQ(wire.size(), kRaceDataBytes);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", wire);
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa)); // unknown tag, skipped
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));   // dropped by this data class

    const auto fields = decode_race(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.flags, 0x00000005u);
    CHECK_EQ(fields.data.maleHeight, 1.05f);
    CHECK_EQ(fields.data.femaleHeight, 0.95f);
    CHECK_EQ(fields.data.maleWeight, 1.1f);
    CHECK_EQ(fields.data.femaleWeight, 0.9f);
    CHECK_EQ(fields.data.skillBonuses.front().skill, 0);
    CHECK_EQ(fields.data.skillBonuses.front().bonus, 2);
    CHECK_EQ(fields.data.skillBonuses.back().skill, 6);
    CHECK_EQ(fields.data.skillBonuses.back().bonus, 8);
}

TEST_CASE(decode_race_keeps_part_zero_models_of_both_sections)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "NAM0", {});
    put_tag(payload, "MNAM", {});
    put_tag(payload, "INDX", part(0));
    put_tag(payload, "MODL", text("Characters\\Head\\HeadHuman.nif"));
    put_tag(payload, "INDX", part(1));
    put_tag(payload, "MODL", text("Characters\\Head\\EarsHuman.nif"));
    put_tag(payload, "NAM1", {});
    put_tag(payload, "MNAM", {});
    put_tag(payload, "INDX", part(0));
    put_tag(payload, "MODL", text("characters\\_Male\\UpperBody.nif"));
    put_tag(payload, "FNAM", {});
    put_tag(payload, "INDX", part(0));
    put_tag(payload, "MODL", text("Characters\\_Male\\FemaleUpperBody.NIF"));

    const auto fields = decode_race(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.maleHeadModel, std::string("Characters\\Head\\HeadHuman.nif"));
    CHECK_EQ(fields.maleBodyModel, std::string("characters\\_Male\\UpperBody.nif"));
    CHECK_EQ(fields.femaleBodyModel, std::string("Characters\\_Male\\FemaleUpperBody.NIF"));
    CHECK(fields.femaleHeadModel.empty()); // no female head section in this record
}

TEST_CASE(decode_race_reads_voice_hair_and_eye_links)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "VTCK", form_ids({0x00001234u, 0x00005678u}));
    put_tag(payload, "DNAM", form_ids({0x00000a01u, 0x00000a02u}));
    put_tag(payload, "HNAM", form_ids({0x0000c001u, 0x0000c002u, 0x0000c003u}));
    put_tag(payload, "ENAM", form_id(0x0000d001u));

    auto fields = decode_race(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.maleVoice, 0x00001234u);
    CHECK_EQ(fields.femaleVoice, 0x00005678u);
    CHECK_EQ(fields.maleHairStyle, 0x00000a01u);
    CHECK_EQ(fields.femaleHairStyle, 0x00000a02u);
    CHECK_EQ(fields.hair.size(), 3u);
    CHECK_EQ(fields.hair[0], 0x0000c001u);
    CHECK_EQ(fields.hair[1], 0x0000c002u);
    CHECK_EQ(fields.hair[2], 0x0000c003u);
    CHECK_EQ(fields.eyes.size(), 1u);
    CHECK_EQ(fields.eyes[0], 0x0000d001u);

    // A four-byte VTCK is the reference's "use the engine default voice types" form; it is not read.
    payload.clear();
    put_tag(payload, "VTCK", form_id(0x0000ffffu));
    fields = decode_race(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.maleVoice, 0u);
    CHECK_EQ(fields.femaleVoice, 0u);
}

TEST_CASE(decode_race_defaults_when_optional_tags_are_missing)
{
    const auto fields = decode_race(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.data.flags, 0u);
    CHECK_EQ(fields.data.maleHeight, 1.0f);   // ResetFormData
    CHECK_EQ(fields.data.femaleHeight, 1.0f); // ResetFormData
    CHECK_EQ(fields.data.maleWeight, 1.0f);   // ResetFormData
    CHECK_EQ(fields.data.femaleWeight, 1.0f); // ResetFormData
    CHECK_EQ(fields.data.skillBonuses.front().skill, -1); // ResetFormData
    CHECK_EQ(fields.data.skillBonuses.front().bonus, 0);
    CHECK_EQ(fields.data.skillBonuses.back().skill, -1);
    CHECK_EQ(fields.maleVoice, 0u);
    CHECK_EQ(fields.femaleVoice, 0u);
    CHECK_EQ(fields.maleHairStyle, 0u);
    CHECK_EQ(fields.femaleHairStyle, 0u);
    CHECK(fields.hair.empty());
    CHECK(fields.eyes.empty());
    CHECK(fields.maleHeadModel.empty());
    CHECK(fields.femaleHeadModel.empty());
    CHECK(fields.maleBodyModel.empty());
    CHECK(fields.femaleBodyModel.empty());
}

TEST_CASE(decode_race_rejects_short_fixed_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(kRaceDataBytes - 1, 0));
    auto fields = decode_race(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);

    payload.clear();
    put_tag(payload, "DNAM", std::vector<std::uint8_t>(7, 0));
    fields = decode_race(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DNAM") != std::string::npos);

    payload.clear();
    put_tag(payload, "INDX", std::vector<std::uint8_t>(3, 0));
    fields = decode_race(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("INDX") != std::string::npos);
}

TEST_CASE(race_constructs_through_the_factory)
{
    register_race_form();
    CHECK_EQ(port_form_size(12), sizeof(TESRace));

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("HumanRace"));
    put_tag(payload, "FULL", text("Human"));
    put_tag(payload, "DATA", race_data(0x00000001u, 1.0f, 1.0f, 1.0f, 1.0f));
    put_tag(payload, "VTCK", form_ids({0x00000011u, 0x00000012u}));
    put_tag(payload, "ENAM", form_id(0x00000013u));

    alignas(TESRace) unsigned char memory[sizeof(TESRace)] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(12, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 12u);

    auto* race = static_cast<TESRace*>(form);
    CHECK_EQ(race->editor_id(), std::string("HumanRace"));
    CHECK_EQ(race->full_name(), std::string("Human"));
    CHECK_EQ(race->data().flags, 0x00000001u);
    CHECK_EQ(race->male_voice(), 0x00000011u);
    CHECK_EQ(race->female_voice(), 0x00000012u);
    CHECK_EQ(race->eyes().size(), 1u);
    race->~TESRace();
}

TEST_CASE(race_factory_refuses_a_malformed_record)
{
    register_race_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(12, 0));

    alignas(TESRace) unsigned char memory[sizeof(TESRace)] = {};
    const char* error = nullptr;
    CHECK(construct_form(12, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
