#include "form_factory.hpp"
#include "tes_hair.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <utility>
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

TEST_CASE(decode_hair_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("HairMessy"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    put_tag(payload, "FULL", text("Messy Hair"));
    put_tag(payload, "MODL", text("characters\\hair\\hairmessy.nif"));
    put_tag(payload, "ICON", text("characters\\hair\\hairmessy.dds"));
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x0d});
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{0xaa});

    const auto fields = decode_hair(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("HairMessy"));
    CHECK_EQ(fields.fullName, std::string("Messy Hair"));
    CHECK_EQ(fields.model, std::string("characters\\hair\\hairmessy.nif"));
    CHECK_EQ(fields.icon, std::string("characters\\hair\\hairmessy.dds"));
    CHECK_EQ(fields.flags, 0x0du);
}

TEST_CASE(hair_flag_helpers_follow_the_data_byte)
{
    HairFields fields;
    fields.flags = 0x0f;   // playable, not male, not female, fixed colour
    const TESHair all(std::move(fields));
    CHECK_EQ(all.flags(), 0x0fu);
    CHECK(all.is_playable());
    CHECK(!all.is_male_allowed());
    CHECK(!all.is_female_allowed());
    CHECK(all.is_fixed_color());

    // 0x0d = 0x01 playable + 0x04 not female + 0x08 fixed colour, so male is the only allowed sex.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x0d});
    const auto decoded = decode_hair(payload.data(), payload.size());
    CHECK(decoded.error.empty());
    const TESHair partial(std::move(decoded));
    CHECK_EQ(partial.flags(), 0x0du);
    CHECK(partial.is_playable());
    CHECK(partial.is_male_allowed());
    CHECK(!partial.is_female_allowed());
    CHECK(partial.is_fixed_color());

    // An absent DATA byte leaves ResetFormData's 0: unplayable, both sexes allowed, no fixed colour.
    const std::vector<std::uint8_t> noData;
    const auto empty = decode_hair(noData.data(), noData.size());
    CHECK(empty.error.empty());
    CHECK_EQ(empty.flags, 0u);
}

TEST_CASE(decode_hair_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Bald"));

    const auto fields = decode_hair(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Bald"));
    CHECK(fields.fullName.empty());
    CHECK(fields.model.empty());
    CHECK(fields.icon.empty());
    CHECK_EQ(fields.flags, 0u);

    TESHair hair;
    CHECK_EQ(hair.form_type(), 10u);
    CHECK(hair.editor_id().empty());
    CHECK(hair.full_name().empty());
    CHECK(hair.model().empty());
    CHECK(hair.icon().empty());
    CHECK_EQ(hair.flags(), 0u);
    CHECK(!hair.is_playable());
    CHECK(hair.is_male_allowed());
    CHECK(hair.is_female_allowed());
    CHECK(!hair.is_fixed_color());
}

TEST_CASE(decode_hair_rejects_short_fixed_size_chunks)
{
    for (const auto* tag : {"DATA", "OBND"})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, tag, {});
        const auto fields = decode_hair(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(tag) != std::string::npos);
    }

    // The flag byte is fixed size; a short OBND is malformed for the same reason.
    std::vector<std::uint8_t> shortObnd;
    put_tag(shortObnd, "OBND", std::vector<std::uint8_t>(11, 0));
    const auto fields = decode_hair(shortObnd.data(), shortObnd.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);
}

TEST_CASE(hair_constructs_through_the_factory_as_type_10)
{
    register_hair_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("HairMessy"));
    put_tag(payload, "FULL", text("Messy Hair"));
    put_tag(payload, "MODL", text("characters\\hair\\hairmessy.nif"));
    put_tag(payload, "ICON", text("characters\\hair\\hairmessy.dds"));
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x09});

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(TESHair::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 10u);
    CHECK_EQ(port_form_size(TESHair::kFormType), sizeof(TESHair));

    auto* hair = static_cast<TESHair*>(form);
    CHECK_EQ(hair->editor_id(), std::string("HairMessy"));
    CHECK_EQ(hair->full_name(), std::string("Messy Hair"));
    CHECK_EQ(hair->model(), std::string("characters\\hair\\hairmessy.nif"));
    CHECK_EQ(hair->icon(), std::string("characters\\hair\\hairmessy.dds"));
    CHECK_EQ(hair->flags(), 0x09u);
    CHECK(hair->is_playable());
    CHECK(hair->is_fixed_color());   // 0x09 = playable + fixed colour
    form->~FormBase();
}
