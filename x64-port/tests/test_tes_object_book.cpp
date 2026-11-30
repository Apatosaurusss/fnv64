#include "form_factory.hpp"
#include "tes_object_book.hpp"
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

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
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

std::vector<std::uint8_t> id(std::uint32_t value)
{
    std::vector<std::uint8_t> bytes;
    put_u32(bytes, value);
    return bytes;
}

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> bytes;
    for (const auto value : {-2, -3, -4, 8, 9, 10})
        put_u16(bytes, static_cast<std::uint16_t>(value));
    return bytes;
}
} // namespace

TEST_CASE(decode_book_reads_the_reference_tags_and_keeps_form_ids_fixed_width)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("SkillBook"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "FULL", text("The Art of War"));
    put_tag(payload, "MODL", text("books\\artofwar.nif"));
    put_tag(payload, "ICON", text("interface\\icons\\book.dds"));
    put_tag(payload, "MICO", text("interface\\icons\\message.dds"));
    put_tag(payload, "SCRI", id(0x02001234));
    put_tag(payload, "ENAM", id(0x01005678));
    put_tag(payload, "ANAM", {0x34, 0x12});
    put_tag(payload, "DESC", {});
    put_tag(payload, "YNAM", id(0x03000011));
    put_tag(payload, "ZNAM", id(0x03000022));
    put_tag(payload, "DATA", {0x01, 0x2a});

    const auto fields = decode_book(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("SkillBook"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -2);
    CHECK_EQ(fields.bounds.max[2], 10);
    CHECK_EQ(fields.fullName, std::string("The Art of War"));
    CHECK_EQ(fields.model, std::string("books\\artofwar.nif"));
    CHECK_EQ(fields.icon, std::string("interface\\icons\\book.dds"));
    CHECK_EQ(fields.messageIcon, std::string("interface\\icons\\message.dds"));
    CHECK_EQ(fields.script, 0x02001234u);
    CHECK_EQ(fields.enchantment, 0x01005678u);
    CHECK_EQ(fields.enchantmentAmount, 0x1234u);
    CHECK(fields.hasDescription);
    CHECK_EQ(fields.pickupSound, 0x03000011u);
    CHECK_EQ(fields.putdownSound, 0x03000022u);
    CHECK_EQ(fields.bookFlags, 1u);
    CHECK_EQ(fields.teachesSkill, 42);
}

TEST_CASE(decode_book_defaults_missing_data_and_accepts_both_enchantment_aliases)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EITM", id(0x12345678));
    put_tag(payload, "EAMT", {0x78, 0x56});
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0xcc));
    put_tag(payload, "MODD", {0x01});
    put_tag(payload, "MOSD", {0x02});
    put_tag(payload, "MODS", {0, 0, 0, 0});

    const auto fields = decode_book(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.enchantment, 0x12345678u);
    CHECK_EQ(fields.enchantmentAmount, 0x5678u);
    CHECK_EQ(fields.bookFlags, 0u);
    CHECK_EQ(fields.teachesSkill, -1);
    CHECK((fields.bookFlags & 1u) == 0);
    CHECK(!fields.hasDescription);
}

TEST_CASE(decode_book_rejects_short_fixed_size_chunks)
{
    for (const auto* tag : {"OBND", "SCRI", "EITM", "ENAM", "YNAM", "ZNAM", "EAMT", "ANAM", "DATA"})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, tag, {});
        CHECK(!decode_book(payload.data(), payload.size()).error.empty());
    }
}

TEST_CASE(book_constructs_through_the_factory_with_reference_type)
{
    register_book_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", {0x01, 0xff});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(TESObjectBOOK::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), TESObjectBOOK::kFormType);
    auto* book = static_cast<TESObjectBOOK*>(form);
    CHECK(book->is_scroll());
    CHECK_EQ(book->teaches_skill_index(), -1);
    form->~FormBase();
}

TEST_CASE(book_factory_refuses_a_truncated_data_chunk)
{
    register_book_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", {0x01});
    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(TESObjectBOOK::kFormType, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
