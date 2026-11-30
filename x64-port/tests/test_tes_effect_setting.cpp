#include "form_factory.hpp"
#include "tes_effect_setting.hpp"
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
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_float(std::vector<std::uint8_t>& out, float value)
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

// The 72-byte EffectSetting__EffectSettingData as serialized in DATA. One dword per reference field, in the x86
// struct's order; the two unused bytes at +0x16 are written as zero.
std::vector<std::uint8_t> effect_data(std::uint32_t flags, float baseCost, std::uint32_t associatedForm,
                                      std::int32_t magicSchool, std::int32_t resistance,
                                      std::uint16_t counterEffectCount, std::uint32_t light, float projectileSpeed,
                                      std::uint32_t effectShader, std::uint32_t enchantEffectShader,
                                      std::uint32_t castSound, std::uint32_t boltSound, std::uint32_t hitSound,
                                      std::uint32_t areaSound, float enchantmentFactor, float barterFactor,
                                      std::uint32_t archetype, std::int32_t actorValue)
{
    std::vector<std::uint8_t> data;
    put_u32(data, flags);
    put_float(data, baseCost);
    put_u32(data, associatedForm);
    put_u32(data, static_cast<std::uint32_t>(magicSchool));
    put_u32(data, static_cast<std::uint32_t>(resistance));
    put_u16(data, counterEffectCount);
    put_u16(data, 0); // unused
    put_u32(data, light);
    put_float(data, projectileSpeed);
    put_u32(data, effectShader);
    put_u32(data, enchantEffectShader);
    put_u32(data, castSound);
    put_u32(data, boltSound);
    put_u32(data, hitSound);
    put_u32(data, areaSound);
    put_float(data, enchantmentFactor);
    put_float(data, barterFactor);
    put_u32(data, archetype);
    put_u32(data, static_cast<std::uint32_t>(actorValue));
    return data;
}

std::vector<std::uint8_t> minimal_data()
{
    return effect_data(0, 0.0f, 0, 0, 0, 0, 0, 1.0f, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f, 0, 0);
}
} // namespace

TEST_CASE(decode_effect_reads_data_archetype_and_counter_effects)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TestEffect"));
    put_tag(payload, "FULL", text("Test Effect"));
    put_tag(payload, "MODL", text("effects\\test.nif"));
    put_tag(payload, "ICON", text("interface\\icons\\test.dds"));
    put_tag(payload, "DESC", text("Deals test damage."));
    put_tag(payload, "DATA", effect_data(0x00000225u, 12.5f, 0x0000A1B2u, 3, 61, 2, 0x0000ABCDu, 2.5f,
                                         0x0000EF01u, 0x0000EF02u, 0x0000A001u, 0x0000A002u, 0x0000A003u,
                                         0x0000A004u, 1.25f, 0.75f, 1, 42));
    put_tag(payload, "ZZZZ", {0xaa, 0xbb}); // unknown tags are skipped
    put_tag(payload, "ESCE", form_id(0x00011111));
    put_tag(payload, "ESCE", form_id(0x00022222));

    const auto fields = decode_effect(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("TestEffect"));
    CHECK_EQ(fields.fullName, std::string("Test Effect"));
    CHECK_EQ(fields.model, std::string("effects\\test.nif"));
    CHECK_EQ(fields.icon, std::string("interface\\icons\\test.dds"));
    CHECK_EQ(fields.description, std::string("Deals test damage."));

    CHECK_EQ(fields.data.flags, 0x00000225u);
    CHECK_EQ(fields.data.baseCost, 12.5f);
    CHECK_EQ(fields.data.associatedForm, 0x0000A1B2u);
    CHECK_EQ(fields.data.magicSchool, 3);
    CHECK_EQ(fields.data.resistance, 61);
    CHECK_EQ(fields.data.counterEffectCount, 2u);
    CHECK_EQ(fields.data.light, 0x0000ABCDu);
    CHECK_EQ(fields.data.projectileSpeed, 2.5f);
    CHECK_EQ(fields.data.effectShader, 0x0000EF01u);
    CHECK_EQ(fields.data.enchantEffectShader, 0x0000EF02u);
    CHECK_EQ(fields.data.castSound, 0x0000A001u);
    CHECK_EQ(fields.data.boltSound, 0x0000A002u);
    CHECK_EQ(fields.data.hitSound, 0x0000A003u);
    CHECK_EQ(fields.data.areaSound, 0x0000A004u);
    CHECK_EQ(fields.data.enchantmentFactor, 1.25f);
    CHECK_EQ(fields.data.barterFactor, 0.75f);
    CHECK_EQ(fields.data.archetype, 1u); // raw value, and inside DATA rather than a tag of its own
    CHECK_EQ(fields.data.actorValue, 42);

    // ESCE keeps record order: the reference list prepends, but the serialized sequence is what is decoded here.
    CHECK_EQ(fields.counterEffects.size(), static_cast<std::size_t>(2));
    CHECK_EQ(fields.counterEffects[0], 0x00011111u);
    CHECK_EQ(fields.counterEffects[1], 0x00022222u);
}

TEST_CASE(decode_effect_defaults_when_data_is_absent)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_effect(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Defaults"));
    CHECK(fields.fullName.empty());
    CHECK(fields.model.empty());
    CHECK(fields.icon.empty());
    CHECK(fields.description.empty());

    // EffectSetting::EffectSetting initializes speed to 1.0 and the three signed fields to -1; everything else is 0.
    CHECK_EQ(fields.data.flags, 0u);
    CHECK_EQ(fields.data.baseCost, 0.0f);
    CHECK_EQ(fields.data.associatedForm, 0u);
    CHECK_EQ(fields.data.magicSchool, -1);
    CHECK_EQ(fields.data.resistance, -1);
    CHECK_EQ(fields.data.counterEffectCount, 0u);
    CHECK_EQ(fields.data.light, 0u);
    CHECK_EQ(fields.data.projectileSpeed, 1.0f);
    CHECK_EQ(fields.data.effectShader, 0u);
    CHECK_EQ(fields.data.enchantEffectShader, 0u);
    CHECK_EQ(fields.data.castSound, 0u);
    CHECK_EQ(fields.data.boltSound, 0u);
    CHECK_EQ(fields.data.hitSound, 0u);
    CHECK_EQ(fields.data.areaSound, 0u);
    CHECK_EQ(fields.data.enchantmentFactor, 0.0f);
    CHECK_EQ(fields.data.barterFactor, 0.0f);
    CHECK_EQ(fields.data.archetype, 0u);
    CHECK_EQ(fields.data.actorValue, -1);
    CHECK(fields.counterEffects.empty());
}

TEST_CASE(decode_effect_rejects_short_fixed_size_chunks)
{
    std::vector<std::uint8_t> shortData = minimal_data();
    shortData.pop_back();
    CHECK_EQ(shortData.size(), static_cast<std::size_t>(71));

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ShortData"));
    put_tag(payload, "DATA", shortData);
    CHECK(!decode_effect(payload.data(), payload.size()).error.empty());

    std::vector<std::uint8_t> emptyData;
    std::vector<std::uint8_t> emptyPayload;
    put_tag(emptyPayload, "DATA", emptyData);
    CHECK(!decode_effect(emptyPayload.data(), emptyPayload.size()).error.empty());

    std::vector<std::uint8_t> shortCounter;
    put_tag(shortCounter, "ESCE", {1, 2, 3});
    CHECK(!decode_effect(shortCounter.data(), shortCounter.size()).error.empty());
}

TEST_CASE(decode_effect_counter_count_follows_the_decoded_list)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", effect_data(0, 0.0f, 0, 0, 0, 9, 0, 1.0f, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f, 0, -1));
    put_tag(payload, "ESCE", form_id(0x00033333));

    const auto fields = decode_effect(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.counterEffects.size(), static_cast<std::size_t>(1));
    CHECK_EQ(fields.counterEffects[0], 0x00033333u);
    // Load rewrites m_sCounterEffectCount from counterEffects, so the stale declared nine becomes one.
    CHECK_EQ(fields.data.counterEffectCount, 1u);
}

TEST_CASE(effect_constructs_through_the_factory)
{
    register_effect_form();

    const EffectSetting defaulted;
    CHECK_EQ(defaulted.archetype(), 0u);
    CHECK_EQ(defaulted.script_effect(), 0u); // value-modifier payload is not a SCPT

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryEffect"));
    put_tag(payload, "FULL", text("Factory Effect"));
    put_tag(payload, "DATA", effect_data(0x10u, 3.0f, 0x00044444u, 2, 64, 0, 0, 1.0f, 0, 0, 0, 0, 0, 0,
                                        2.0f, 3.0f, 1, 33));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(EffectSetting::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 16u);

    auto* effect = static_cast<EffectSetting*>(form);
    CHECK_EQ(effect->editor_id(), std::string("FactoryEffect"));
    CHECK_EQ(effect->full_name(), std::string("Factory Effect"));
    CHECK_EQ(effect->flags(), 0x10u);
    CHECK_EQ(effect->base_cost(), 3.0f);
    CHECK_EQ(effect->associated_form(), 0x00044444u);
    CHECK_EQ(effect->magic_school(), 2);
    CHECK_EQ(effect->resistance(), 64);
    CHECK_EQ(effect->counter_effect_count(), 0u);
    CHECK_EQ(effect->projectile_speed(), 1.0f);
    CHECK_EQ(effect->enchantment_factor(), 2.0f);
    CHECK_EQ(effect->barter_factor(), 3.0f);
    CHECK_EQ(effect->archetype(), 1u);
    CHECK_EQ(effect->actor_value(), 33);
    CHECK(effect->is_script_effect());
    CHECK_EQ(effect->script_effect(), 0x00044444u); // archetype 1 types DATA+0x08 as the SCPT reference
    CHECK(effect->counter_effects().empty());
    form->~FormBase();
}
