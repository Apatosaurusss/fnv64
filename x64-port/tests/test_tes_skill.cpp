#include "tes_skill.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_s16(std::vector<std::uint8_t>& out, std::int16_t value)
{
    put_u16(out, static_cast<std::uint16_t>(value));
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

std::vector<std::uint8_t> bound_volume()
{
    std::vector<std::uint8_t> data;
    put_s16(data, -1);
    put_s16(data, -2);
    put_s16(data, -3);
    put_s16(data, 4);
    put_s16(data, 5);
    put_s16(data, 6);
    return data;
}

std::vector<std::uint8_t> skill_data(std::int32_t skill, std::int32_t attribute, std::int32_t specialization,
                                     float useValueFirst, float useValueSecond)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(skill));
    put_u32(data, static_cast<std::uint32_t>(attribute));
    put_u32(data, static_cast<std::uint32_t>(specialization));
    put_f32(data, useValueFirst);
    put_f32(data, useValueSecond);
    return data;
}
} // namespace

TEST_CASE(decode_skill_reads_every_load_switch_case)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("SkillBlade"));
    put_tag(payload, "OBND", bound_volume());
    put_tag(payload, "DESC", text("Blade description"));
    put_tag(payload, "ICON", text("\\Textures\\Menus\\skills\\blade.dds"));
    put_tag(payload, "DATA", skill_data(2, 0, 1, 0.5f, 1.25f));
    put_tag(payload, "ANAM", text("Apprentice text"));
    put_tag(payload, "JNAM", text("Journeyman text"));
    put_tag(payload, "ENAM", text("Expert text"));
    put_tag(payload, "MNAM", text("Master text"));
    // LoadForm has no INDX case; SaveForm writes the tag but never reads it back from a record.
    std::vector<std::uint8_t> indx;
    put_u32(indx, 99);
    put_tag(payload, "INDX", indx);
    put_tag(payload, "ZZZZ", {0xaa});

    const auto fields = decode_skill(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("SkillBlade"));

    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[1], -2);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 4);
    CHECK_EQ(fields.bounds.max[1], 5);
    CHECK_EQ(fields.bounds.max[2], 6);

    CHECK(fields.hasDescription);
    CHECK_EQ(fields.description, std::string("Blade description"));
    CHECK_EQ(fields.icon, std::string("Textures\\Menus\\skills\\blade.dds"));

    CHECK_EQ(fields.data.skill, 2);   // INDX must not override the DATA skill word
    CHECK_EQ(fields.data.attribute, 0);
    CHECK_EQ(fields.data.specialization, 1);
    CHECK_EQ(fields.data.useValueFirst, 0.5f);
    CHECK_EQ(fields.data.useValueSecond, 1.25f);

    CHECK_EQ(fields.rankDescriptions[0], std::string("Apprentice text"));
    CHECK_EQ(fields.rankDescriptions[1], std::string("Journeyman text"));
    CHECK_EQ(fields.rankDescriptions[2], std::string("Expert text"));
    CHECK_EQ(fields.rankDescriptions[3], std::string("Master text"));
}

TEST_CASE(skill_data_defaults_match_initialize_component)
{
    TESSkill skill;
    CHECK_EQ(skill.form_type(), 15u);
    CHECK(skill.editor_id().empty());
    CHECK(!skill.bounds().present);
    CHECK(!skill.has_description());
    CHECK(skill.description().empty());
    CHECK(skill.icon().empty());

    CHECK_EQ(skill.data().skill, -1);
    CHECK_EQ(skill.data().attribute, 5);
    CHECK_EQ(skill.data().specialization, 0);
    CHECK_EQ(skill.data().useValueFirst, 1.0f);
    CHECK_EQ(skill.data().useValueSecond, 1.0f);

    for (const auto& description : skill.rank_descriptions())
        CHECK(description.empty());
    CHECK(skill.rank_description(4).empty());

    // No DATA chunk leaves the constructor values alone.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("SkillNoData"));
    const auto fields = decode_skill(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("SkillNoData"));
    CHECK_EQ(fields.data.skill, -1);
    CHECK_EQ(fields.data.attribute, 5);
    CHECK_EQ(fields.data.specialization, 0);
    CHECK_EQ(fields.data.useValueFirst, 1.0f);
    CHECK_EQ(fields.data.useValueSecond, 1.0f);
}

TEST_CASE(decode_skill_zero_fills_short_fixed_chunks)
{
    std::vector<std::uint8_t> payload;
    // DATA is 5 bytes: the skill word plus the low byte of the attribute word.
    std::vector<std::uint8_t> shortData;
    put_u32(shortData, 3);
    shortData.push_back(7);
    put_tag(payload, "DATA", shortData);

    // OBND is 4 bytes: only min.x and min.y are present.
    std::vector<std::uint8_t> shortBounds;
    put_s16(shortBounds, 100);
    put_s16(shortBounds, -200);
    put_tag(payload, "OBND", shortBounds);

    const auto fields = decode_skill(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.skill, 3);
    CHECK_EQ(fields.data.attribute, 7);          // remaining bytes of the zero-filled word
    CHECK_EQ(fields.data.specialization, 0);
    CHECK_EQ(fields.data.useValueFirst, 0.0f);   // not the constructor default
    CHECK_EQ(fields.data.useValueSecond, 0.0f);

    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], 100);
    CHECK_EQ(fields.bounds.min[1], -200);
    CHECK_EQ(fields.bounds.min[2], 0);
    CHECK_EQ(fields.bounds.max[0], 0);
    CHECK_EQ(fields.bounds.max[1], 0);
    CHECK_EQ(fields.bounds.max[2], 0);
}

TEST_CASE(decode_skill_treats_broken_subrecord_framing_as_an_error)
{
    // A declared payload size larger than the bytes that follow it.
    const std::vector<std::uint8_t> oversized{'E', 'D', 'I', 'D', 0x20, 0x00, 'X'};
    CHECK(!decode_skill(oversized.data(), oversized.size()).error.empty());

    // A header cut short before its two-byte size completes.
    const std::vector<std::uint8_t> truncated{'E', 'D', 'I', 'D', 0x01};
    CHECK(!decode_skill(truncated.data(), truncated.size()).error.empty());
}

TEST_CASE(skill_constructs_through_its_factory_entry_as_type_15)
{
    // test_form_factory currently occupies slot 15 with a stub, so this file exercises the real constructor directly
    // rather than construct_form(15). register_skill_form() is the production entry point.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("SkillGuns"));
    put_tag(payload, "DATA", skill_data(9, 3, 2, 0.75f, 2.0f));
    put_tag(payload, "ICON", text("Interface\\Icons\\guns.dds"));
    put_tag(payload, "ANAM", text("Novice"));

    alignas(FormBase) unsigned char memory[2048] = {};
    auto* form = construct_skill_record(memory, payload.data(), payload.size());
    CHECK(form != nullptr);
    CHECK_EQ(form->form_type(), 15u);

    auto* skill = static_cast<TESSkill*>(form);
    CHECK_EQ(skill->editor_id(), std::string("SkillGuns"));
    CHECK_EQ(skill->data().skill, 9);
    CHECK_EQ(skill->data().attribute, 3);
    CHECK_EQ(skill->data().specialization, 2);
    CHECK_EQ(skill->use_value_first(), 0.75f);
    CHECK_EQ(skill->use_value_second(), 2.0f);
    CHECK_EQ(skill->icon(), std::string("Interface\\Icons\\guns.dds"));
    CHECK_EQ(skill->apprentice_text(), std::string("Novice"));
    CHECK(skill->journeyman_text().empty());
    CHECK(!skill->bounds().present);
    form->~FormBase();
}

TEST_CASE(skill_factory_entry_rejects_a_broken_record)
{
    const std::vector<std::uint8_t> payload{'D', 'A', 'T', 'A', 0xff, 0xff, 0x01};

    alignas(FormBase) unsigned char memory[2048] = {};
    CHECK(construct_skill_record(memory, payload.data(), payload.size()) == nullptr);
}
