#include "form_factory.hpp"
#include "tes_class.hpp"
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

void put_current_data(std::vector<std::uint8_t>& out)
{
    put_u32(out, 0x21);
    put_u32(out, 0x22);
    put_u32(out, 0x23);
    put_u32(out, 0x24);
    out.push_back(0xa5);
    out.insert(out.end(), 3, 0); // wire padding
    put_u32(out, 0x12345678);
    out.push_back(4); // training skill index
    out.push_back(5); // training level
    out.insert(out.end(), 2, 0); // wire padding
}

void put_legacy_data(std::vector<std::uint8_t>& out)
{
    put_u32(out, 0x31);
    put_u32(out, 0x32);
    put_u32(out, 0x33);
    out.push_back(0x7a);
    out.insert(out.end(), 3, 0); // alignment before services
    put_u32(out, 0x01020304);
    out.push_back(6);
    out.push_back(7);
    out.insert(out.end(), 2, 0);
}
} // namespace

TEST_CASE(decode_class_reads_current_data_and_embedded_attributes)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "FULL", {'C', 'l', 'a', 's', 's', 0});
    put_tag(payload, "ICON", {'c', 'l', 'a', 's', 's', '.', 'd', 'd', 's', 0});
    std::vector<std::uint8_t> data;
    put_current_data(data);
    data.insert(data.end(), {1, 2, 3, 4, 5, 6, 7}); // 28-byte data + TESAttributes size adjustment (7)
    put_tag(payload, "DATA", data);
    put_tag(payload, "DESC", {});

    const auto fields = decode_class(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.fullName, std::string("Class"));
    CHECK_EQ(fields.icon, std::string("class.dds"));
    CHECK(fields.hasDescription);
    CHECK_EQ(fields.data.taggedSkills[0], 0x21);
    CHECK_EQ(fields.data.taggedSkills[3], 0x24);
    CHECK_EQ(fields.data.flags, 0xa5u);
    CHECK_EQ(fields.data.services, 0x12345678);
    CHECK_EQ(fields.data.trainingSkill, 4u);
    CHECK_EQ(fields.data.trainingLevel, 5u);
    CHECK_EQ(fields.attributes[0], 1u);
    CHECK_EQ(fields.attributes[6], 7u);
}

TEST_CASE(decode_class_converts_legacy_three_skill_data)
{
    std::vector<std::uint8_t> payload;
    std::vector<std::uint8_t> data;
    put_legacy_data(data);
    put_tag(payload, "DATA", data);

    const auto fields = decode_class(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.taggedSkills[0], 0x31);
    CHECK_EQ(fields.data.taggedSkills[2], 0x33);
    CHECK_EQ(fields.data.taggedSkills[3], -1);
    CHECK_EQ(fields.data.flags, 0x7au);
    CHECK_EQ(fields.data.services, 0x01020304);
    CHECK_EQ(fields.data.trainingSkill, 6u);
    CHECK_EQ(fields.data.trainingLevel, 7u);
    CHECK_EQ(fields.attributes[0], 5u);
}

TEST_CASE(decode_class_reads_legacy_data_with_appended_and_standalone_attributes)
{
    std::vector<std::uint8_t> payload;
    std::vector<std::uint8_t> legacy;
    put_legacy_data(legacy);
    legacy.insert(legacy.end(), {11, 12, 13, 14, 15, 16, 17});
    put_tag(payload, "DATA", legacy);
    put_tag(payload, "ATTR", {21, 22, 23, 24, 25, 26, 27});

    const auto fields = decode_class(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.taggedSkills[2], 0x33);
    CHECK_EQ(fields.attributes[0], 21u); // A later ATTR subrecord replaces the DATA extension.
    CHECK_EQ(fields.attributes[6], 27u);
}

TEST_CASE(decode_class_keeps_constructor_defaults_and_rejects_short_attributes)
{
    const auto defaults = decode_class(nullptr, 0);
    CHECK(defaults.error.empty());
    CHECK_EQ(defaults.data.taggedSkills[0], -1);
    CHECK_EQ(defaults.attributes[6], 5u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "ATTR", {1, 2, 3, 4, 5, 6});
    CHECK(!decode_class(payload.data(), payload.size()).error.empty());
}

TEST_CASE(class_factory_registers_clas_type_7)
{
    register_class_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "FULL", {'T', 'e', 's', 't', 0});
    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    auto* form = construct_form(TESClass::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 7u);
    CHECK_EQ(static_cast<TESClass*>(form)->full_name(), std::string("Test"));
    form->~FormBase();
}

TEST_CASE(class_save_data_uses_four_little_endian_skill_ids)
{
    ClassData source;
    source.taggedSkills = {{0x01020304, -2, 0, 0x12345678}};
    const auto encoded = encode_class_save_data(source, kClassSkillsChangeMask);
    const std::vector<std::uint8_t> expected{4, 3, 2, 1, 0xfe, 0xff, 0xff, 0xff,
                                             0, 0, 0, 0, 0x78, 0x56, 0x34, 0x12};
    CHECK_EQ(encoded, expected);
    CHECK(encode_class_save_data(source, 0).empty());
}

TEST_CASE(class_save_data_decodes_atomically_and_respects_change_mask)
{
    ClassData restored;
    restored.taggedSkills = {{9, 8, 7, 6}};
    const std::vector<std::uint8_t> bytes{0xaa, 4, 3, 2, 1, 0xfe, 0xff, 0xff, 0xff,
                                          0, 0, 0, 0, 0x78, 0x56, 0x34, 0x12, 0xbb};
    std::size_t cursor = 1;
    CHECK(apply_class_save_data(restored, bytes.data(), bytes.size(), cursor, kClassSkillsChangeMask));
    CHECK_EQ(cursor, 17u);
    CHECK_EQ(restored.taggedSkills[0], 0x01020304);
    CHECK_EQ(restored.taggedSkills[1], -2);
    CHECK_EQ(restored.taggedSkills[2], 0);
    CHECK_EQ(restored.taggedSkills[3], 0x12345678);

    const auto previousSkills = restored.taggedSkills;
    const auto previousCursor = cursor;
    CHECK(apply_class_save_data(restored, bytes.data(), bytes.size(), cursor, 0));
    CHECK_EQ(cursor, previousCursor);
    CHECK_EQ(restored.taggedSkills, previousSkills);

    cursor = bytes.size() - 4;
    CHECK(!apply_class_save_data(restored, bytes.data(), bytes.size(), cursor, kClassSkillsChangeMask));
    CHECK_EQ(cursor, bytes.size() - 4);
    CHECK_EQ(restored.taggedSkills, previousSkills);
}
