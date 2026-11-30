#include "form_factory.hpp"
#include "tes_object_creature.hpp"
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

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof bits);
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

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> data;
    const std::int16_t values[] = {-1, -2, -3, 4, 5, 6};
    for (const auto value : values)
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

// The 24-byte ACBS shape TESActorBaseData::Save writes. bytes may be 24, or larger to prove the tail is ignored.
std::vector<std::uint8_t> acbs(std::uint32_t flags, std::uint16_t fatigue, std::uint16_t level,
                               std::uint16_t calcLevelMin, std::uint16_t calcLevelMax,
                               std::uint16_t speedMultiplier, float karma, std::uint16_t disposition,
                               std::uint16_t templateFlags, std::size_t bytes = kCreatureAcbsBytes)
{
    std::vector<std::uint8_t> data;
    put_u32(data, flags);
    put_u16(data, fatigue);
    put_u16(data, 0x7777); // +0x06, cleared by the reference and not exposed
    put_u16(data, level);
    put_u16(data, calcLevelMin);
    put_u16(data, calcLevelMax);
    put_u16(data, speedMultiplier);
    put_f32(data, karma);
    put_u16(data, disposition);
    put_u16(data, templateFlags);
    data.resize(bytes, 0);
    return data;
}
} // namespace

TEST_CASE(decode_creature_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyCreature"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "FULL", text("Mole Rat"));
    put_tag(payload, "MODL", text("creatures\\molerat.nif"));
    put_tag(payload, "MODT", text("not a model path"));
    put_tag(payload, "MODS", text("ignored texture swap"));

    std::vector<std::uint8_t> data;
    data.insert(data.end(), {5, 60, 61, 62});
    put_tag(payload, "DATA", data);
    put_tag(payload, "ACBS", acbs(0x00000412u, 100, 12, 1, 30, 120, 1.25f, 50, 0x0040));
    put_tag(payload, "RNAM", std::vector<std::uint8_t>{40});

    std::vector<std::uint8_t> value;
    put_f32(value, 1.5f);
    put_tag(payload, "BNAM", value);
    value.clear();
    put_f32(value, 0.25f);
    put_tag(payload, "WNAM", value);
    value.clear();
    put_f32(value, 3.0f);
    put_tag(payload, "TNAM", value);

    put_tag(payload, "NAM4", form_id(7));
    put_tag(payload, "NAM5", form_id(2));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "EITM", form_id(0x00012346));
    put_tag(payload, "EAMT", std::vector<std::uint8_t>{0x34, 0x12});
    put_tag(payload, "ZNAM", form_id(0x00012347));
    put_tag(payload, "PNAM", form_id(0x00012348));
    put_tag(payload, "CNAM", form_id(0x00012349));
    put_tag(payload, "LNAM", form_id(0x0001234a));
    put_tag(payload, "CSCR", form_id(0x0001234b));
    put_tag(payload, "INAM", form_id(0x0001234c));
    put_tag(payload, "VTCK", form_id(0x0001234d));
    put_tag(payload, "TPLT", form_id(0x0001234e));
    put_tag(payload, "SPEL", form_id(0x00000100));
    put_tag(payload, "SPEL", form_id(0x00000101));

    std::vector<std::uint8_t> faction;
    put_u32(faction, 0x00000200);
    faction.push_back(2);
    faction.push_back(3);
    put_u16(faction, 0x1234);
    put_tag(payload, "SNAM", faction);

    put_tag(payload, "CSDT", form_id(6));
    put_tag(payload, "CSDI", form_id(0x00000300));
    put_tag(payload, "CSDC", std::vector<std::uint8_t>{25});
    put_tag(payload, "ZZZZ", text("ignored"));

    const auto fields = decode_creature(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyCreature"));
    CHECK_EQ(fields.fullName, std::string("Mole Rat"));
    CHECK_EQ(fields.model, std::string("creatures\\molerat.nif")); // MODL only
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.max[2], 6);
    CHECK_EQ(fields.data.type, 5u);
    CHECK_EQ(fields.data.combatSkill, 60u);
    CHECK_EQ(fields.data.magicSkill, 61u);
    CHECK_EQ(fields.data.stealthSkill, 62u);
    CHECK_EQ(fields.acbs.size(), kCreatureAcbsBytes);
    CHECK_EQ(fields.actorBase.flags, 0x00000412u);
    CHECK_EQ(fields.actorBase.fatigue, 100u);
    CHECK_EQ(fields.actorBase.level, 12u);
    CHECK_EQ(fields.actorBase.calcLevelMin, 1u);
    CHECK_EQ(fields.actorBase.calcLevelMax, 30u);
    CHECK_EQ(fields.actorBase.speedMultiplier, 120u);
    CHECK_EQ(fields.actorBase.karma, 1.25f);
    CHECK_EQ(fields.actorBase.disposition, 50u);
    CHECK_EQ(fields.actorBase.templateFlags, 0x0040u);
    CHECK_EQ(fields.attackReach, 40u);
    CHECK_EQ(fields.baseScale, 1.5f);
    CHECK_EQ(fields.footWeight, 0.25f);
    CHECK_EQ(fields.turnSpeed, 3.0f);
    CHECK_EQ(fields.bloodImpactMaterial, 7u);
    CHECK_EQ(fields.soundLevel, 2u);
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.unarmedAttackEffect, 0x00012346u);
    CHECK_EQ(fields.unarmedAttackAnimation, 0x1234u);
    CHECK_EQ(fields.combatStyle, 0x00012347u);
    CHECK_EQ(fields.bodyPartData, 0x00012348u);
    CHECK_EQ(fields.impactDataSet, 0x00012349u);
    CHECK_EQ(fields.meleeWeaponList, 0x0001234au);
    CHECK_EQ(fields.soundCreature, 0x0001234bu);
    CHECK_EQ(fields.deathItem, 0x0001234cu);
    CHECK_EQ(fields.voiceType, 0x0001234du);
    CHECK_EQ(fields.templateForm, 0x0001234eu);
    CHECK_EQ(fields.actorSpells.size(), 2u);
    CHECK_EQ(fields.actorSpells[1], 0x00000101u);
    CHECK_EQ(fields.factions.size(), 1u);
    CHECK_EQ(fields.factions[0].faction, 0x00000200u);
    CHECK_EQ(fields.factions[0].rank, 2u);
    CHECK_EQ(fields.factions[0].unknown06, 0x1234u);
    CHECK_EQ(fields.sounds.size(), 1u);
    CHECK_EQ(fields.sounds[0].type, 6);
    CHECK_EQ(fields.sounds[0].sound, 0x00000300u);
    CHECK_EQ(fields.sounds[0].chance, 25u);
}

TEST_CASE(decode_creature_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyCreature"));

    const auto fields = decode_creature(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.data.type, 0u);
    CHECK_EQ(fields.data.combatSkill, 50u);
    CHECK_EQ(fields.data.magicSkill, 50u);
    CHECK_EQ(fields.data.stealthSkill, 50u);
    CHECK_EQ(fields.acbs.size(), kCreatureAcbsBytes);
    CHECK_EQ(fields.actorBase.flags, 0u);
    CHECK_EQ(fields.actorBase.fatigue, 0u);
    CHECK_EQ(fields.actorBase.level, 0u);
    CHECK_EQ(fields.actorBase.speedMultiplier, 0u);
    CHECK_EQ(fields.actorBase.karma, 0.0f);
    CHECK_EQ(fields.actorBase.disposition, 0u);
    CHECK_EQ(fields.attackReach, 32u);
    CHECK_EQ(fields.baseScale, 1.0f);
    CHECK_EQ(fields.footWeight, 0.0f);
    CHECK_EQ(fields.turnSpeed, 0.0f);
    CHECK_EQ(fields.bloodImpactMaterial, 6u);
    CHECK_EQ(fields.soundLevel, 1u);
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.unarmedAttackEffect, 0u);
    CHECK_EQ(fields.unarmedAttackAnimation, 0u);
    CHECK(fields.actorSpells.empty());
    CHECK(fields.factions.empty());
    CHECK(fields.sounds.empty());
}

TEST_CASE(decode_creature_accepts_a_28_byte_acbs_but_keeps_the_24_byte_retail_prefix)
{
    static_assert(kCreatureAcbsBytes == 24, "retail ACBS is 24 bytes");

    std::vector<std::uint8_t> payload;
    put_tag(payload, "ACBS", acbs(0x80000000u, 0, 5, 0, 0, 0, 0.0f, 0, 0, 28));

    const auto fields = decode_creature(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.acbs.size(), 24u);
    CHECK_EQ(fields.actorBase.flags, 0x80000000u);
    CHECK_EQ(fields.actorBase.level, 5u);
    CHECK_EQ(fields.acbs.back(), 0u); // bytes 24..27 are not stored
}

TEST_CASE(decode_creature_rejects_a_short_fixed_size_chunk)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "ACBS", acbs(0, 0, 0, 0, 0, 0, 0.0f, 0, 0, 23));
        const auto fields = decode_creature(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", std::vector<std::uint8_t>{1, 2, 3});
        const auto fields = decode_creature(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "EAMT", std::vector<std::uint8_t>{1});
        const auto fields = decode_creature(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "RNAM", std::vector<std::uint8_t>{});
        const auto fields = decode_creature(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(creature_constructs_through_the_factory)
{
    register_creature_form();
    register_creature_form(); // a second registration is refused by the factory, not a crash

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryCreature"));
    put_tag(payload, "FULL", text("Coyote"));
    put_tag(payload, "MODL", text("creatures\\coyote.nif"));
    std::vector<std::uint8_t> data;
    data.insert(data.end(), {0, 55, 56, 57});
    put_tag(payload, "DATA", data);
    put_tag(payload, "ACBS", acbs(0, 0, 9, 0, 0, 0, 0.0f, 0, 0));
    put_tag(payload, "RNAM", std::vector<std::uint8_t>{30});

    alignas(FormBase) unsigned char memory[2048] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(43, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 43u);

    auto* creature = static_cast<TESCreature*>(form);
    CHECK_EQ(creature->editor_id(), std::string("FactoryCreature"));
    CHECK_EQ(creature->full_name(), std::string("Coyote"));
    CHECK_EQ(creature->model(), std::string("creatures\\coyote.nif"));
    CHECK_EQ(creature->creature_type(), 0u);
    CHECK_EQ(creature->data().combatSkill, 55u);
    CHECK_EQ(creature->attack_reach(), 30u);
    CHECK_EQ(creature->acbs().size(), kCreatureAcbsBytes);
    CHECK_EQ(creature->actor_base().level, 9u);
    form->~FormBase();
}

TEST_CASE(creature_factory_refuses_a_malformed_record)
{
    register_creature_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "ACBS", acbs(0, 0, 0, 0, 0, 0, 0.0f, 0, 0, 12));

    alignas(FormBase) unsigned char memory[2048] = {};
    const char* error = nullptr;
    CHECK(construct_form(43, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(std::string(error).find("rejected") != std::string::npos);
}
