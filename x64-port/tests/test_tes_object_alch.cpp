#include "form_factory.hpp"
#include "tes_object_alch.hpp"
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

std::vector<std::uint8_t> bounds(std::int16_t minX, std::int16_t maxX)
{
    std::vector<std::uint8_t> data;
    put_u16(data, static_cast<std::uint16_t>(minX));
    put_u16(data, 0);
    put_u16(data, 0);
    put_u16(data, static_cast<std::uint16_t>(maxX));
    put_u16(data, 0);
    put_u16(data, 0);
    return data;
}

// AlchemyItemData/ENIT: value, flags byte plus three unused bytes, withdrawal effect, addiction chance, consume sound.
std::vector<std::uint8_t> state(std::int32_t value, std::uint8_t flags, std::uint32_t withdrawal, float chance,
                                std::uint32_t sound)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    data.push_back(flags);
    data.insert(data.end(), 3, 0);
    put_u32(data, withdrawal);
    put_float(data, chance);
    put_u32(data, sound);
    return data;
}

// MagicEffectEntry/EFIT: magnitude, area, duration, range/type, actor value.
std::vector<std::uint8_t> effect_data(std::int32_t magnitude, std::uint32_t area, std::uint32_t duration,
                                      std::uint32_t range, std::int32_t actorValue)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(magnitude));
    put_u32(data, area);
    put_u32(data, duration);
    put_u32(data, range);
    put_u32(data, static_cast<std::uint32_t>(actorValue));
    return data;
}
} // namespace

TEST_CASE(decode_alch_reads_weight_state_and_effects)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Stimpak"));
    put_tag(payload, "OBND", bounds(-4, 4));
    put_tag(payload, "FULL", text("Stimpak"));
    put_tag(payload, "MODL", text("clutter\\stimpak.nif"));
    put_tag(payload, "ICON", text("interface\\icons\\stimpak.dds"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "YNAM", form_id(0x00012346));
    put_tag(payload, "ZNAM", form_id(0x00012347));
    put_tag(payload, "ETYP", form_id(0xffffffff)); // -1, none
    put_tag(payload, "DATA", [] {
        std::vector<std::uint8_t> data;
        put_float(data, 0.5f);
        return data;
    }());
    put_tag(payload, "ENIT", state(75, 0x04, 0x00012348, 0.25f, 0x00012349));
    put_tag(payload, "EFID", form_id(0x00023456));
    put_tag(payload, "EFIT", effect_data(10, 0, 5, 0, 16));
    put_tag(payload, "EFID", form_id(0x00023457));
    put_tag(payload, "EFIT", effect_data(2, 40, 0, 2, -1));

    const auto fields = decode_alch(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Stimpak"));
    CHECK_EQ(fields.fullName, std::string("Stimpak"));
    CHECK_EQ(fields.model, std::string("clutter\\stimpak.nif"));
    CHECK_EQ(fields.icon, std::string("interface\\icons\\stimpak.dds"));
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.pickupSound, 0x00012346u);
    CHECK_EQ(fields.putdownSound, 0x00012347u);
    CHECK_EQ(fields.equipmentType, -1);
    CHECK_EQ(fields.weight, 0.5f);
    CHECK_EQ(fields.value, 75);
    CHECK_EQ(fields.flags, 0x04u);
    CHECK_EQ(fields.withdrawalEffect, 0x00012348u);
    CHECK_EQ(fields.addictionChance, 0.25f);
    CHECK_EQ(fields.consumeSound, 0x00012349u);
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -4);
    CHECK_EQ(fields.bounds.max[0], 4);

    CHECK_EQ(fields.effects.size(), static_cast<std::size_t>(2));
    CHECK_EQ(fields.effects[0].effect, 0x00023456u);
    CHECK_EQ(fields.effects[0].magnitude, 10);
    CHECK_EQ(fields.effects[0].area, 0u);
    CHECK_EQ(fields.effects[0].duration, 5u);
    CHECK_EQ(fields.effects[0].range, 0u);
    CHECK_EQ(fields.effects[0].actorValue, 16);
    CHECK_EQ(fields.effects[1].effect, 0x00023457u);
    CHECK_EQ(fields.effects[1].magnitude, 2);
    CHECK_EQ(fields.effects[1].area, 40u);
    CHECK_EQ(fields.effects[1].duration, 0u);
    CHECK_EQ(fields.effects[1].range, 2u);
    CHECK_EQ(fields.effects[1].actorValue, -1);
}

TEST_CASE(decode_alch_accepts_value_weight_and_legacy_state_data)
{
    // MISC-style pair: value then weight.
    std::vector<std::uint8_t> pair;
    put_tag(pair, "EDID", text("Pair"));
    std::vector<std::uint8_t> valueWeight;
    put_u32(valueWeight, 40);
    put_float(valueWeight, 1.25f);
    put_tag(pair, "DATA", valueWeight);

    const auto pairFields = decode_alch(pair.data(), pair.size());
    CHECK(pairFields.error.empty());
    CHECK_EQ(pairFields.value, 40);
    CHECK_EQ(pairFields.weight, 1.25f);

    // Reference AlchemyItemData block carried in DATA.
    std::vector<std::uint8_t> legacy;
    put_tag(legacy, "EDID", text("Legacy"));
    put_tag(legacy, "DATA", state(12, 0x02, 0x00034567, 0.1f, 0x00034568));

    const auto legacyFields = decode_alch(legacy.data(), legacy.size());
    CHECK(legacyFields.error.empty());
    CHECK_EQ(legacyFields.value, 12);
    CHECK_EQ(legacyFields.flags, 0x02u);
    CHECK_EQ(legacyFields.withdrawalEffect, 0x00034567u);
    CHECK_EQ(legacyFields.addictionChance, 0.1f);
    CHECK_EQ(legacyFields.consumeSound, 0x00034568u);
}

TEST_CASE(decode_alch_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_alch(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Empty"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(fields.icon.empty());
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.equipmentType, -1);
    CHECK_EQ(fields.weight, 0.0f);
    CHECK_EQ(fields.value, -1);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.withdrawalEffect, 0u);
    CHECK_EQ(fields.addictionChance, 0.0f);
    CHECK_EQ(fields.consumeSound, 0u);
    CHECK(fields.effects.empty());
    CHECK_EQ(fields.bounds.present, false);
}

TEST_CASE(decode_alch_rejects_short_fixed_size_chunks)
{
    struct ShortChunk
    {
        const char* tag;
        std::vector<std::uint8_t> data;
    };

    const std::vector<ShortChunk> chunks{
        {"OBND", std::vector<std::uint8_t>(11, 0)},
        {"SCRI", std::vector<std::uint8_t>{1, 2, 3}},
        {"YNAM", std::vector<std::uint8_t>{1, 2, 3}},
        {"ZNAM", std::vector<std::uint8_t>{1, 2, 3}},
        {"ETYP", std::vector<std::uint8_t>{1, 2, 3}},
        {"DATA", std::vector<std::uint8_t>{1, 2, 3}},
        {"ENIT", std::vector<std::uint8_t>(19, 0)},
        {"EFID", std::vector<std::uint8_t>{1, 2, 3}},
        {"EFIT", std::vector<std::uint8_t>(19, 0)},
    };

    for (const auto& chunk : chunks)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, chunk.tag, chunk.data);
        const auto fields = decode_alch(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(alch_constructs_through_the_factory)
{
    register_builtin_forms();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Stimpak"));
    put_tag(payload, "FULL", text("Stimpak"));
    put_tag(payload, "MODL", text("clutter\\stimpak.nif"));
    put_tag(payload, "ICON", text("interface\\icons\\stimpak.dds"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "DATA", [] {
        std::vector<std::uint8_t> data;
        put_float(data, 0.5f);
        return data;
    }());
    put_tag(payload, "ENIT", state(75, 0x04, 0, 0.0f, 0));
    put_tag(payload, "EFID", form_id(0x00023456));
    put_tag(payload, "EFIT", effect_data(10, 0, 5, 0, 16));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(47, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 47u);

    auto* alch = static_cast<AlchemyItem*>(form);
    CHECK_EQ(alch->full_name(), std::string("Stimpak"));
    CHECK_EQ(alch->model(), std::string("clutter\\stimpak.nif"));
    CHECK_EQ(alch->icon(), std::string("interface\\icons\\stimpak.dds"));
    CHECK_EQ(alch->script(), 0x00012345u);
    CHECK_EQ(alch->weight(), 0.5f);
    CHECK_EQ(alch->value(), 75);
    CHECK_EQ(alch->flags(), 0x04u);
    CHECK_EQ(alch->effects().size(), static_cast<std::size_t>(1));
    CHECK_EQ(alch->effects()[0].effect, 0x00023456u);
    CHECK_EQ(alch->effects()[0].magnitude, 10);
    form->~FormBase();
}
