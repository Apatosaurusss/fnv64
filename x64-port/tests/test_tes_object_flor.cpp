#include "form_factory.hpp"
#include "tes_object_flor.hpp"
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

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> data;
    for (const auto value : {-2, -3, -4, 8, 9, 10})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}
} // namespace

TEST_CASE(decode_flor_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyFlora"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "FULL", text("Mutfruit Plant"));
    put_tag(payload, "MODL", text("plants\\mutfruit.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "PFIG", form_id(0x00012346));
    put_tag(payload, "PFPC", std::vector<std::uint8_t>{40, 25, 0, 0});

    const auto fields = decode_flor(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyFlora"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -2);
    CHECK_EQ(fields.bounds.max[2], 10);
    CHECK_EQ(fields.fullName, std::string("Mutfruit Plant"));
    CHECK_EQ(fields.model, std::string("plants\\mutfruit.nif"));
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.ingredient, 0x00012346u);
    CHECK_EQ(fields.produceChance[0], 40u);
    CHECK_EQ(fields.produceChance[1], 25u);
    CHECK_EQ(fields.produceChance[2], 0u);
}

TEST_CASE(decode_flor_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_flor(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Empty"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.ingredient, 0u);
    CHECK_EQ(fields.produceChance[0], 0u);
    CHECK_EQ(fields.produceChance[3], 0u);
}

TEST_CASE(decode_flor_ignores_unknown_tags_and_model_auxiliaries)
{
    // MODD is a one-byte flag, MODS the texture-swap list; treating either as a string would overwrite MODL.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "MODL", text("plants\\keep.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0xcc));
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0x01});
    put_tag(payload, "MOSD", std::vector<std::uint8_t>{0x02});
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0, 0, 0, 0});
    put_tag(payload, "PFIG", form_id(0x0000beef));

    const auto fields = decode_flor(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("plants\\keep.nif"));
    CHECK_EQ(fields.ingredient, 0x0000beefu);
}

TEST_CASE(decode_flor_rejects_a_short_fixed_size_chunk)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PFIG", std::vector<std::uint8_t>{1, 2});
        const auto fields = decode_flor(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PFPC", std::vector<std::uint8_t>{1, 2, 3});
        const auto fields = decode_flor(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));
        const auto fields = decode_flor(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(flor_constructs_through_the_factory)
{
    register_flor_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Mutfruit"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "MODL", text("plants\\mutfruit.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "PFIG", form_id(0x00012346));
    put_tag(payload, "PFPC", std::vector<std::uint8_t>{10, 20, 30, 40});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(38, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 38u);

    auto* flor = static_cast<TESObjectFLOR*>(form);
    CHECK_EQ(flor->model(), std::string("plants\\mutfruit.nif"));
    CHECK(flor->bounds().present);
    CHECK_EQ(flor->bounds().max[2], 10);
    CHECK_EQ(flor->script(), 0x00012345u);
    CHECK_EQ(flor->ingredient(), 0x00012346u);
    CHECK_EQ(flor->production_chances()[3], 40u);
    form->~FormBase();
}

TEST_CASE(flor_factory_refuses_a_malformed_record)
{
    register_flor_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "PFIG", std::vector<std::uint8_t>{3, 0});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(38, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
