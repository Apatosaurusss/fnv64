#include "form_factory.hpp"
#include "tes_eyes.hpp"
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
    out.push_back(static_cast<std::uint8_t>(value));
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

TEST_CASE(decode_eyes_reads_owned_fields_and_flag_byte)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EyesBlue"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    put_tag(payload, "FULL", text("Blue Eyes"));
    put_tag(payload, "ICON", text("textures\\menus\\icons\\eyes.dds"));
    put_tag(payload, "DATA", {5});
    put_tag(payload, "ZZZZ", {0xaa});

    const auto fields = decode_eyes(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.fullName, std::string("Blue Eyes"));
    CHECK_EQ(fields.icon, std::string("textures\\menus\\icons\\eyes.dds"));
    CHECK_EQ(fields.flags, 5u);
}

TEST_CASE(eyes_flag_helpers_preserve_unrelated_bits)
{
    TESEyes eyes;
    CHECK(!eyes.is_flag_set());
    CHECK(eyes.is_male_allowed());
    CHECK(eyes.is_female_allowed());

    eyes.set_flag(true);
    eyes.set_male(false);
    eyes.set_female(false);
    CHECK(eyes.is_flag_set());
    CHECK(!eyes.is_male_allowed());
    CHECK(!eyes.is_female_allowed());
    CHECK_EQ(eyes.flags(), 7u);

    eyes.set_male(true);
    CHECK_EQ(eyes.flags(), 5u);
    eyes.set_flag(false);
    CHECK_EQ(eyes.flags(), 4u);
}

TEST_CASE(eyes_rejects_short_fixed_size_chunks)
{
    for (const auto* tag : {"DATA", "OBND"})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, tag, {});
        CHECK(!decode_eyes(payload.data(), payload.size()).error.empty());
    }

    std::vector<std::uint8_t> shortObnd;
    put_tag(shortObnd, "OBND", std::vector<std::uint8_t>(11, 0));
    CHECK(!decode_eyes(shortObnd.data(), shortObnd.size()).error.empty());
}

TEST_CASE(eyes_constructs_through_factory_as_type_11)
{
    register_eyes_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "FULL", text("Green"));
    put_tag(payload, "DATA", {2});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    auto* form = construct_form(TESEyes::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 11u);
    auto* eyes = static_cast<TESEyes*>(form);
    CHECK_EQ(eyes->full_name(), std::string("Green"));
    CHECK(!eyes->is_male_allowed());
    form->~FormBase();
}
