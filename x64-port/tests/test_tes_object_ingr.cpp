#include "form_factory.hpp"
#include "tes_object_ingr.hpp"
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

// The 20-byte MagicEffectEntry that EffectItem::Load reads from EFIT.
std::vector<std::uint8_t> efit(std::int32_t magnitude, std::int32_t area, std::int32_t duration, std::int32_t range,
                               std::int32_t actorValue)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(magnitude));
    put_u32(data, static_cast<std::uint32_t>(area));
    put_u32(data, static_cast<std::uint32_t>(duration));
    put_u32(data, static_cast<std::uint32_t>(range));
    put_u32(data, static_cast<std::uint32_t>(actorValue));
    return data;
}

std::vector<std::uint8_t> data_value_weight(std::int32_t value, float weight)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    put_f32(data, weight);
    return data;
}
} // namespace

TEST_CASE(decode_ingr_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NukaCola"));
    put_tag(payload, "MODL", text("ingredients\\nukacola.nif"));
    put_tag(payload, "FULL", text("Nuka-Cola"));
    put_tag(payload, "SCRI", form_id(0x0001ab01));
    put_tag(payload, "ICON", text("ingredients\\nukacola.dds"));
    put_tag(payload, "DATA", data_value_weight(20, 0.5f));
    put_tag(payload, "EFID", form_id(0x0002bc02));
    put_tag(payload, "EFIT", efit(5, 0, 30, 0, 0xff));

    const auto fields = decode_ingr(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("NukaCola"));
    CHECK_EQ(fields.model, std::string("ingredients\\nukacola.nif"));
    CHECK_EQ(fields.fullName, std::string("Nuka-Cola"));
    CHECK_EQ(fields.script, 0x0001ab01u);
    CHECK_EQ(fields.icon, std::string("ingredients\\nukacola.dds"));
    CHECK_EQ(fields.value, 20);
    CHECK_EQ(fields.weight, 0.5f);
    CHECK_EQ(fields.effectCount, 1u);
    CHECK_EQ(fields.effects[0].effect, 0x0002bc02u);
    CHECK_EQ(fields.effects[0].magnitude, 5);
    CHECK_EQ(fields.effects[0].duration, 30);
    CHECK_EQ(fields.effects[0].range, 0);
    CHECK_EQ(fields.effects[0].actorValue, 0xff);
    CHECK_EQ(fields.bounds.present, false);
}

TEST_CASE(decode_ingr_preserves_effect_order_and_fields)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TwoEffects"));
    put_tag(payload, "EFID", form_id(0x00000101));
    put_tag(payload, "EFIT", efit(1, 2, 3, 4, 5));
    put_tag(payload, "EFID", form_id(0x00000202));
    put_tag(payload, "EFIT", efit(11, 12, 13, 14, 15));

    const auto fields = decode_ingr(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.effectCount, 2u);

    CHECK_EQ(fields.effects[0].effect, 0x00000101u);
    CHECK_EQ(fields.effects[0].magnitude, 1);
    CHECK_EQ(fields.effects[0].area, 2);
    CHECK_EQ(fields.effects[0].duration, 3);
    CHECK_EQ(fields.effects[0].range, 4);
    CHECK_EQ(fields.effects[0].actorValue, 5);

    CHECK_EQ(fields.effects[1].effect, 0x00000202u);
    CHECK_EQ(fields.effects[1].magnitude, 11);
    CHECK_EQ(fields.effects[1].area, 12);
    CHECK_EQ(fields.effects[1].duration, 13);
    CHECK_EQ(fields.effects[1].range, 14);
    CHECK_EQ(fields.effects[1].actorValue, 15);
}

TEST_CASE(decode_ingr_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_ingr(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(fields.icon.empty());
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.value, 0);
    CHECK_EQ(fields.weight, 0.0f);
    CHECK_EQ(fields.effectCount, 0u);
    CHECK_EQ(fields.effects[0].effect, 0u);
    CHECK_EQ(fields.effects[0].magnitude, 0);
    CHECK_EQ(fields.effects[0].actorValue, -1);
    CHECK_EQ(fields.bounds.present, false);
}

TEST_CASE(decode_ingr_rejects_a_short_efit)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EFID", form_id(0x00000101));
    put_tag(payload, "EFIT", std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12});

    const auto fields = decode_ingr(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(decode_ingr_zero_fills_a_short_data_chunk)
{
    // GetChunkData zero-fills the eight-byte value/weight block, so the three present bytes become the value and the
    // weight stays zero.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{1, 2, 3});

    const auto fields = decode_ingr(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.value, 0x00030201);
    CHECK_EQ(fields.weight, 0.0f);
}

TEST_CASE(ingr_constructs_through_the_factory)
{
    register_ingr_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NukaCola"));
    put_tag(payload, "MODL", text("ingredients\\nukacola.nif"));
    put_tag(payload, "FULL", text("Nuka-Cola"));
    put_tag(payload, "SCRI", form_id(0x0001ab01));
    put_tag(payload, "DATA", data_value_weight(20, 0.5f));
    put_tag(payload, "EFID", form_id(0x0002bc02));
    put_tag(payload, "EFIT", efit(5, 0, 30, 0, 0xff));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(29, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 29u);

    auto* ingr = static_cast<IngredientItem*>(form);
    CHECK_EQ(ingr->editor_id(), std::string("NukaCola"));
    CHECK_EQ(ingr->value(), 20);
    CHECK_EQ(ingr->weight(), 0.5f);
    CHECK_EQ(ingr->effect_count(), 1u);
    CHECK_EQ(ingr->effect(0).effect, 0x0002bc02u);
    CHECK_EQ(ingr->effect(0).magnitude, 5);
    form->~FormBase();
}
