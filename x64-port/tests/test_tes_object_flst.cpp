#include "form_factory.hpp"
#include "tes_object_flst.hpp"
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
} // namespace

TEST_CASE(decode_flst_reads_lnam_in_file_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyFormList"));
    put_tag(payload, "LNAM", form_id(0x00000011));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));   // no case in BGSListForm::Load
    put_tag(payload, "LNAM", form_id(0x00000022));
    put_tag(payload, "LNAM", form_id(0x00000033));

    const auto fields = decode_flst(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyFormList"));
    CHECK_EQ(fields.forms.size(), 3u);
    CHECK_EQ(fields.forms[0], 0x00000011u);
    CHECK_EQ(fields.forms[1], 0x00000022u);
    CHECK_EQ(fields.forms[2], 0x00000033u);
}

TEST_CASE(decode_flst_defaults_when_list_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyList"));

    const auto fields = decode_flst(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EmptyList"));
    CHECK(fields.forms.empty());

    // The default object is type 85 with an empty editor ID and no links.
    BGSListForm form;
    CHECK_EQ(form.form_type(), 85u);
    CHECK(form.editor_id().empty());
    CHECK(form.forms().empty());
}

TEST_CASE(decode_flst_rejects_a_short_lnam)
{
    for (const auto& data : {std::vector<std::uint8_t>{1, 2, 3}, std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6},
                             std::vector<std::uint8_t>{}})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "LNAM", data);

        const auto fields = decode_flst(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("LNAM") != std::string::npos);
    }
}

TEST_CASE(flst_constructs_through_the_factory)
{
    register_flst_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryList"));
    put_tag(payload, "LNAM", form_id(0x0000abcd));
    put_tag(payload, "LNAM", form_id(0x0000abce));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(85, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 85u);

    auto* flst = static_cast<BGSListForm*>(form);
    CHECK_EQ(flst->editor_id(), std::string("FactoryList"));
    CHECK_EQ(flst->forms().size(), 2u);
    CHECK_EQ(flst->forms()[0], 0x0000abcdu);
    CHECK_EQ(flst->forms()[1], 0x0000abceu);
    form->~FormBase();
}

TEST_CASE(flst_factory_refuses_a_malformed_record)
{
    register_flst_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "LNAM", std::vector<std::uint8_t>{1, 2});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(85, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
