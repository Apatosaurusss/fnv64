#include "form_factory.hpp"
#include "tes_recipe_category.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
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
} // namespace

TEST_CASE(decode_recipe_category_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("WeaponsMelee"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    put_tag(payload, "FULL", text("Melee Weapons"));
    put_tag(payload, "DATA", {0x03});
    put_tag(payload, "ICON", text("ignored\\texture.dds"));

    const auto fields = decode_recipe_category(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("WeaponsMelee"));
    CHECK_EQ(fields.fullName, std::string("Melee Weapons"));
    CHECK_EQ(fields.data, 0x03u);
}

TEST_CASE(decode_recipe_category_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Ammo"));

    const auto fields = decode_recipe_category(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Ammo"));
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.data, 0u);
}

TEST_CASE(decode_recipe_category_zero_fills_short_data_and_truncates_long_data)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {});
        const auto fields = decode_recipe_category(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.data, 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {0x81, 0x02, 0x03, 0x04});
        const auto fields = decode_recipe_category(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.data, 0x81u);
    }
}

TEST_CASE(decode_recipe_category_rejects_a_short_obnd)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(11, 0));
    CHECK(!decode_recipe_category(payload.data(), payload.size()).error.empty());
}

TEST_CASE(recipe_category_constructs_through_the_factory)
{
    register_recipe_category_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Food"));
    put_tag(payload, "FULL", text("Food"));
    put_tag(payload, "DATA", {0x00});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(BGSRecipeCategory::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 107u);

    auto* category = static_cast<BGSRecipeCategory*>(form);
    CHECK_EQ(category->editor_id(), std::string("Food"));
    CHECK_EQ(category->full_name(), std::string("Food"));
    CHECK_EQ(category->data(), 0u);
    form->~FormBase();
}

TEST_CASE(recipe_category_factory_refuses_a_malformed_record)
{
    register_recipe_category_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(BGSRecipeCategory::kFormType, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
