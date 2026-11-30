#include "form_factory.hpp"
#include "tes_spell_item.hpp"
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

// The 16-byte FNV SPIT core: type, cost, level, flags plus three unused bytes.
std::vector<std::uint8_t> spit_core(std::uint32_t type, std::int32_t cost, std::uint32_t level, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    put_u32(data, type);
    put_u32(data, static_cast<std::uint32_t>(cost));
    put_u32(data, level);
    data.push_back(flags);
    data.insert(data.end(), 3, 0);
    return data;
}

// The 28-byte extended SPIT: the core followed by cast time, range and charge time.
std::vector<std::uint8_t> spit_extended(std::uint32_t type, std::int32_t cost, std::uint32_t level, std::uint8_t flags,
                                        float castTime, std::uint32_t range, float chargeTime)
{
    std::vector<std::uint8_t> data = spit_core(type, cost, level, flags);
    put_float(data, castTime);
    put_u32(data, range);
    put_float(data, chargeTime);
    return data;
}

// MagicEffectEntry/EFIT: magnitude, area, duration, range/type, actor value.
std::vector<std::uint8_t> effect_data(std::int32_t magnitude, std::int32_t area, std::int32_t duration,
                                      std::int32_t range, std::int32_t actorValue)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(magnitude));
    put_u32(data, static_cast<std::uint32_t>(area));
    put_u32(data, static_cast<std::uint32_t>(duration));
    put_u32(data, static_cast<std::uint32_t>(range));
    put_u32(data, static_cast<std::uint32_t>(actorValue));
    return data;
}
} // namespace

TEST_CASE(decode_spell_reads_spit_and_effects_in_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NVDLC02Spell"));
    put_tag(payload, "FULL", text("Test Spell"));
    put_tag(payload, "ICON", text("interface\\icons\\spell.dds"));
    put_tag(payload, "MICO", text("interface\\icons\\spell_small.dds"));
    put_tag(payload, "DESC", std::vector<std::uint8_t>(4, 0));
    put_tag(payload, "SPIT", spit_extended(3, 42, 10, 0x41, 1.5f, 2, 0.75f));
    put_tag(payload, "ZZZZ", {0xaa, 0xbb});
    put_tag(payload, "EFID", form_id(0x00023456));
    put_tag(payload, "EFIT", effect_data(10, 0, 5, 0, 16));
    put_tag(payload, "EFID", form_id(0x00023457));
    put_tag(payload, "EFIT", effect_data(2, 40, 0, 2, -1));

    const auto fields = decode_spell(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("NVDLC02Spell"));
    CHECK_EQ(fields.fullName, std::string("Test Spell"));
    CHECK_EQ(fields.icon, std::string("interface\\icons\\spell.dds"));
    CHECK_EQ(fields.messageIcon, std::string("interface\\icons\\spell_small.dds"));
    CHECK(fields.hasDescription);

    CHECK_EQ(fields.spellType, 3u);
    CHECK_EQ(fields.cost, 42);
    CHECK_EQ(fields.level, 10u);
    CHECK_EQ(fields.flags, 0x41u);
    CHECK_EQ(fields.castTime, 1.5f);
    CHECK_EQ(fields.range, 2u);
    CHECK_EQ(fields.chargeTime, 0.75f);

    CHECK_EQ(fields.effects.size(), static_cast<std::size_t>(2));
    CHECK_EQ(fields.effects[0].effect, 0x00023456u);
    CHECK_EQ(fields.effects[0].magnitude, 10);
    CHECK_EQ(fields.effects[0].area, 0);
    CHECK_EQ(fields.effects[0].duration, 5);
    CHECK_EQ(fields.effects[0].range, 0);
    CHECK_EQ(fields.effects[0].actorValue, 16);
    CHECK_EQ(fields.effects[1].effect, 0x00023457u);
    CHECK_EQ(fields.effects[1].magnitude, 2);
    CHECK_EQ(fields.effects[1].area, 40);
    CHECK_EQ(fields.effects[1].duration, 0);
    CHECK_EQ(fields.effects[1].range, 2);
    CHECK_EQ(fields.effects[1].actorValue, -1);
}

TEST_CASE(decode_spell_accepts_the_sixteen_byte_spit_core)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CoreSpell"));
    put_tag(payload, "SPIT", spit_core(4, 7, 0, 0x02));

    const auto fields = decode_spell(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.spellType, 4u);
    CHECK_EQ(fields.cost, 7);
    CHECK_EQ(fields.level, 0u);
    CHECK_EQ(fields.flags, 0x02u);
    CHECK_EQ(fields.castTime, 0.0f);
    CHECK_EQ(fields.range, 0u);
    CHECK_EQ(fields.chargeTime, 0.0f);
}

TEST_CASE(decode_spell_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_spell(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Empty"));
    CHECK(fields.fullName.empty());
    CHECK(fields.icon.empty());
    CHECK(fields.messageIcon.empty());
    CHECK_EQ(fields.hasDescription, false);
    CHECK_EQ(fields.spellType, 0u);
    CHECK_EQ(fields.cost, -1);
    CHECK_EQ(fields.level, 0u);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.castTime, 0.0f);
    CHECK_EQ(fields.range, 0u);
    CHECK_EQ(fields.chargeTime, 0.0f);
    CHECK(fields.effects.empty());
}

TEST_CASE(decode_spell_rejects_short_fixed_size_chunks)
{
    struct ShortChunk
    {
        const char* tag;
        std::vector<std::uint8_t> data;
    };

    const std::vector<ShortChunk> chunks{
        {"SPIT", std::vector<std::uint8_t>(15, 0)},
        {"SPIT", std::vector<std::uint8_t>(20, 0)}, // core complete, extension partial
        {"SPIT", std::vector<std::uint8_t>(27, 0)},
        {"EFID", std::vector<std::uint8_t>{1, 2, 3}},
        {"EFIT", std::vector<std::uint8_t>(19, 0)},
    };

    for (const auto& chunk : chunks)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, chunk.tag, chunk.data);
        const auto fields = decode_spell(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(spell_constructs_through_the_factory)
{
    register_spell_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactorySpell"));
    put_tag(payload, "FULL", text("Factory Spell"));
    put_tag(payload, "SPIT", spit_extended(2, 15, 0, 0x04, 0.5f, 1, 1.25f));
    put_tag(payload, "EFID", form_id(0x00034567));
    put_tag(payload, "EFIT", effect_data(4, 0, 3, 1, 32));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(SpellItem::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 20u);

    auto* spell = static_cast<SpellItem*>(form);
    CHECK_EQ(spell->editor_id(), std::string("FactorySpell"));
    CHECK_EQ(spell->full_name(), std::string("Factory Spell"));
    CHECK_EQ(spell->spell_type(), 2u);
    CHECK_EQ(spell->cost(), 15);
    CHECK_EQ(spell->level(), 0u);
    CHECK_EQ(spell->flags(), 0x04u);
    CHECK_EQ(spell->cast_time(), 0.5f);
    CHECK_EQ(spell->range(), 1u);
    CHECK_EQ(spell->charge_time(), 1.25f);
    CHECK_EQ(spell->effects().size(), static_cast<std::size_t>(1));
    CHECK_EQ(spell->effects()[0].effect, 0x00034567u);
    CHECK_EQ(spell->effects()[0].magnitude, 4);
    CHECK_EQ(spell->effects()[0].duration, 3);
    CHECK_EQ(spell->effects()[0].range, 1);
    CHECK_EQ(spell->effects()[0].actorValue, 32);
    form->~FormBase();
}
