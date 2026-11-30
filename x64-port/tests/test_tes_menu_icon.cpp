#include "form_factory.hpp"
#include "tes_menu_icon.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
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

TEST_CASE(decode_menu_icon_reads_icon_and_ignores_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("IconTest"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    put_tag(payload, "ICON", text("Interface\\Icons\\Test.dds"));
    put_tag(payload, "ZZZZ", {0xaa});

    const auto fields = decode_menu_icon(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.icon, std::string("Interface\\Icons\\Test.dds"));
}

TEST_CASE(menu_icon_rejects_short_obnd)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));
    CHECK(!decode_menu_icon(payload.data(), payload.size()).error.empty());
}

TEST_CASE(menu_icon_factory_registers_micn_as_type_5)
{
    register_menu_icon_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ICON", text("Icons\\Test.dds"));
    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    auto* form = construct_form(BGSMenuIcon::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 5u);
    CHECK_EQ(static_cast<BGSMenuIcon*>(form)->icon(), std::string("Icons\\Test.dds"));
    form->~FormBase();
}
