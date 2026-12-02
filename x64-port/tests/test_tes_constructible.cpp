#include "form_factory.hpp"
#include "tes_constructible.hpp"
#include "test_support.hpp"

#include <array>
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

std::vector<std::uint8_t> u32(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

std::vector<std::uint8_t> cnto(std::uint32_t formId, std::int32_t count)
{
    std::vector<std::uint8_t> data;
    put_u32(data, formId);
    put_u32(data, static_cast<std::uint32_t>(count));
    return data;
}

// A distinctive 28-byte condition image: the first byte identifies the blob.
std::vector<std::uint8_t> condition(std::uint8_t marker)
{
    std::vector<std::uint8_t> data(28, 0);
    for (std::size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<std::uint8_t>(marker + i);
    return data;
}
} // namespace

TEST_CASE(decode_constructible_reads_created_item_count_and_category)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RecipeAmmo556"));
    put_tag(payload, "CNAM", u32(0x00012345));
    put_tag(payload, "NAM1", u32(3));
    put_tag(payload, "BNAM", u32(0x00054321));
    put_tag(payload, "RNAM", u32(0x00077777));

    const auto fields = decode_constructible(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("RecipeAmmo556"));
    CHECK_EQ(fields.createdItem, 0x00012345u);
    CHECK_EQ(fields.createdCount, 3);
    CHECK_EQ(fields.workbench, 0x00054321u);
    CHECK_EQ(fields.requiredItemList, 0x00077777u);
}

TEST_CASE(decode_constructible_keeps_component_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CNTO", cnto(0x00000011, 2));
    put_tag(payload, "CNTO", cnto(0x00000022, 5));
    put_tag(payload, "CNTO", cnto(0x00000033, -1));

    const auto fields = decode_constructible(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.components.size(), std::size_t{3});
    CHECK_EQ(fields.components[0].formId, 0x00000011u);
    CHECK_EQ(fields.components[0].count, 2);
    CHECK_EQ(fields.components[1].formId, 0x00000022u);
    CHECK_EQ(fields.components[1].count, 5);
    CHECK_EQ(fields.components[2].formId, 0x00000033u);
    CHECK_EQ(fields.components[2].count, -1);
}

TEST_CASE(decode_constructible_folds_fvpa_fvpl_pairs)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "FVPA", u32(0x00000044));
    put_tag(payload, "FVPL", u32(7));
    put_tag(payload, "FVPA", u32(0x00000055));
    put_tag(payload, "FVPL", u32(1));

    const auto fields = decode_constructible(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.components.size(), std::size_t{2});
    CHECK_EQ(fields.components[0].formId, 0x00000044u);
    CHECK_EQ(fields.components[0].count, 7);
    CHECK_EQ(fields.components[1].formId, 0x00000055u);
    CHECK_EQ(fields.components[1].count, 1);
}

TEST_CASE(decode_constructible_keeps_condition_blob_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CTDA", condition(0x10));
    put_tag(payload, "CTDA", condition(0x40));
    put_tag(payload, "CTDA", condition(0x80));

    const auto fields = decode_constructible(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.conditions.size(), std::size_t{3});
    const std::array<std::uint8_t, 3> markers{0x10, 0x40, 0x80};
    for (std::size_t index = 0; index < fields.conditions.size(); ++index)
    {
        const auto marker = markers[index];
        CHECK_EQ(fields.conditions[index].size(), std::size_t{28});
        CHECK_EQ(fields.conditions[index][0], marker);
        CHECK_EQ(fields.conditions[index][27], static_cast<std::uint8_t>(marker + 27));
    }
}

TEST_CASE(decode_constructible_uses_defaults)
{
    const auto fields = decode_constructible(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK_EQ(fields.createdItem, 0u);
    // One output when NAM1 is absent.
    CHECK_EQ(fields.createdCount, 1);
    CHECK_EQ(fields.workbench, 0u);
    CHECK_EQ(fields.requiredItemList, 0u);
    CHECK(fields.conditions.empty());
    CHECK(fields.components.empty());
}

TEST_CASE(decode_constructible_rejects_short_fixed_size_chunks)
{
    struct ShortCase
    {
        const char* tag;
        std::vector<std::uint8_t> bytes;
    };

    const ShortCase cases[] = {
        {"CNAM", std::vector<std::uint8_t>(3, 0)},
        {"NAM1", std::vector<std::uint8_t>(3, 0)},
        {"BNAM", std::vector<std::uint8_t>(2, 0)},
        {"RNAM", std::vector<std::uint8_t>(1, 0)},
        {"FVPA", std::vector<std::uint8_t>(3, 0)},
        {"FVPL", std::vector<std::uint8_t>(3, 0)},
        {"CNTO", std::vector<std::uint8_t>(7, 0)},
        {"CTDA", std::vector<std::uint8_t>(27, 0)},
    };

    for (const auto& item : cases)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, item.tag, item.bytes);
        const auto fields = decode_constructible(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(constructible_constructs_through_the_factory)
{
    register_constructible_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RecipeStimpak"));
    put_tag(payload, "CNAM", u32(0x00015169));
    put_tag(payload, "NAM1", u32(2));
    put_tag(payload, "BNAM", u32(0x0000beef));
    put_tag(payload, "RNAM", u32(0x0000cafe));
    put_tag(payload, "CNTO", cnto(0x00001001, 4));
    put_tag(payload, "CTDA", condition(0x90));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(50, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 50u);

    auto* constructible = static_cast<BGSConstructibleObject*>(form);
    CHECK_EQ(constructible->editor_id(), std::string("RecipeStimpak"));
    CHECK_EQ(constructible->created_item(), 0x00015169u);
    CHECK_EQ(constructible->created_count(), 2);
    CHECK_EQ(constructible->workbench(), 0x0000beefu);
    CHECK_EQ(constructible->recipe_category(), 0x0000beefu);
    CHECK_EQ(constructible->required_item_list(), 0x0000cafeu);
    CHECK_EQ(constructible->components().size(), std::size_t{1});
    CHECK_EQ(constructible->components()[0].formId, 0x00001001u);
    CHECK_EQ(constructible->components()[0].count, 4);
    CHECK_EQ(constructible->conditions().size(), std::size_t{1});
    CHECK_EQ(constructible->conditions()[0][0], 0x90u);
    form->~FormBase();
}

TEST_CASE(constructible_factory_refuses_a_malformed_record)
{
    register_constructible_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "NAM1", std::vector<std::uint8_t>(2, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(50, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
