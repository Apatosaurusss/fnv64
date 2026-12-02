#include "form_factory.hpp"
#include "tes_recipe.hpp"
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

std::vector<std::uint8_t> recipe_data(std::uint32_t skill, std::int32_t level, std::uint32_t category,
                                      std::uint32_t subCategory)
{
    std::vector<std::uint8_t> data;
    put_u32(data, skill);
    put_u32(data, static_cast<std::uint32_t>(level));
    put_u32(data, category);
    put_u32(data, subCategory);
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

TEST_CASE(decode_recipe_reads_output_item_and_count)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "RCOD", u32(0x00001001));
    put_tag(payload, "RCQY", u32(4));
    put_tag(payload, "RCOD", u32(0x00001002));
    put_tag(payload, "RCQY", u32(2));

    const auto fields = decode_recipe(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.outputs.size(), std::size_t{2});
    CHECK_EQ(fields.outputs[0].formId, 0x00001001u);
    CHECK_EQ(fields.outputs[0].quantity, 4u);
    CHECK_EQ(fields.outputs[1].formId, 0x00001002u);
    CHECK_EQ(fields.outputs[1].quantity, 2u);
    CHECK(fields.ingredients.empty());
}

TEST_CASE(decode_recipe_keeps_requirement_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "RCIL", u32(0x00000011));
    put_tag(payload, "RCQY", u32(2));
    put_tag(payload, "RCIL", u32(0x00000022));
    put_tag(payload, "RCQY", u32(5));
    put_tag(payload, "RCIL", u32(0x00000033));
    put_tag(payload, "RCQY", u32(1));

    const auto fields = decode_recipe(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.ingredients.size(), std::size_t{3});
    CHECK_EQ(fields.ingredients[0].formId, 0x00000011u);
    CHECK_EQ(fields.ingredients[0].quantity, 2u);
    CHECK_EQ(fields.ingredients[1].formId, 0x00000022u);
    CHECK_EQ(fields.ingredients[1].quantity, 5u);
    CHECK_EQ(fields.ingredients[2].formId, 0x00000033u);
    CHECK_EQ(fields.ingredients[2].quantity, 1u);
    CHECK(fields.outputs.empty());
}

TEST_CASE(decode_recipe_reads_data_skill_and_categories)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Recipe10mmPistol"));
    put_tag(payload, "DATA", recipe_data(6, 25, 0x00012345, 0x00054321));
    // COBJ-shaped tags are not RCPE tags and must be skipped.
    put_tag(payload, "CNAM", u32(0x00099999));
    put_tag(payload, "NAM1", u32(7));
    put_tag(payload, "BNAM", u32(0x00088888));
    put_tag(payload, "RNAM", u32(0x00077777));

    const auto fields = decode_recipe(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Recipe10mmPistol"));
    CHECK_EQ(fields.requiredSkill, 6);
    CHECK_EQ(fields.requiredSkillLevel, 25);
    CHECK_EQ(fields.category, 0x00012345u);
    CHECK_EQ(fields.subCategory, 0x00054321u);
    CHECK(fields.ingredients.empty());
    CHECK(fields.outputs.empty());
}

TEST_CASE(decode_recipe_uses_defaults)
{
    const auto fields = decode_recipe(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    // ClearData sets skill -1, level 0 and clears both category links.
    CHECK_EQ(fields.requiredSkill, -1);
    CHECK_EQ(fields.requiredSkillLevel, 0);
    CHECK_EQ(fields.category, 0u);
    CHECK_EQ(fields.subCategory, 0u);
    CHECK(fields.ingredients.empty());
    CHECK(fields.outputs.empty());
    CHECK(fields.conditions.empty());
}

TEST_CASE(decode_recipe_ignores_unpaired_and_zero_quantity_items)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "RCIL", u32(0x00000044)); // no RCQY
    put_tag(payload, "RCOD", u32(0x00000055));
    put_tag(payload, "RCQY", u32(0));          // zero quantity is not added
    put_tag(payload, "RCQY", u32(9));          // no pending item

    const auto fields = decode_recipe(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.ingredients.empty());
    CHECK(fields.outputs.empty());
}

TEST_CASE(decode_recipe_rejects_short_fixed_size_chunks)
{
    struct ShortCase
    {
        const char* tag;
        std::vector<std::uint8_t> bytes;
    };

    const ShortCase cases[] = {
        {"DATA", std::vector<std::uint8_t>(15, 0)},
        {"RCIL", std::vector<std::uint8_t>(3, 0)},
        {"RCOD", std::vector<std::uint8_t>(3, 0)},
        {"RCQY", std::vector<std::uint8_t>(3, 0)},
        {"CTDA", std::vector<std::uint8_t>(27, 0)},
    };

    for (const auto& item : cases)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, item.tag, item.bytes);
        const auto fields = decode_recipe(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(recipe_constructs_through_the_factory)
{
    register_recipe_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RecipeStimpak"));
    put_tag(payload, "DATA", recipe_data(6, 30, 0x0000aaaa, 0x0000bbbb));
    put_tag(payload, "RCIL", u32(0x00001001));
    put_tag(payload, "RCQY", u32(2));
    put_tag(payload, "RCIL", u32(0x00001002));
    put_tag(payload, "RCQY", u32(1));
    put_tag(payload, "RCOD", u32(0x00002001));
    put_tag(payload, "RCQY", u32(3));
    put_tag(payload, "CTDA", condition(0x80));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(106, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 106u);

    auto* recipe = static_cast<BGSRecipe*>(form);
    CHECK_EQ(recipe->editor_id(), std::string("RecipeStimpak"));
    CHECK_EQ(recipe->required_skill(), 6);
    CHECK_EQ(recipe->required_skill_level(), 30);
    CHECK_EQ(recipe->category(), 0x0000aaaau);
    CHECK_EQ(recipe->sub_category(), 0x0000bbbbu);
    CHECK_EQ(recipe->ingredients().size(), std::size_t{2});
    CHECK_EQ(recipe->ingredients()[0].formId, 0x00001001u);
    CHECK_EQ(recipe->ingredients()[0].quantity, 2u);
    CHECK_EQ(recipe->ingredients()[1].formId, 0x00001002u);
    CHECK_EQ(recipe->ingredients()[1].quantity, 1u);
    CHECK_EQ(recipe->outputs().size(), std::size_t{1});
    CHECK_EQ(recipe->outputs()[0].formId, 0x00002001u);
    CHECK_EQ(recipe->outputs()[0].quantity, 3u);
    CHECK_EQ(recipe->conditions().size(), std::size_t{1});
    CHECK_EQ(recipe->conditions()[0][0], 0x80u);
    form->~FormBase();
}

TEST_CASE(recipe_factory_refuses_a_malformed_record)
{
    register_recipe_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(12, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(106, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
