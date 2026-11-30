#include "form_factory.hpp"
#include "tes_actor_value.hpp"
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

TEST_CASE(decode_actor_value_reads_record_fields_and_runtime_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("AVHealth"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    put_tag(payload, "FULL", text("Health"));
    put_tag(payload, "DESC", text("Your general well-being."));
    put_tag(payload, "ICON", text("\\Interface\\Icons\\health.dds"));
    put_tag(payload, "ANAM", text("HP"));
    put_tag(payload, "ZZZZ", {0xaa});

    const auto fields = decode_actor_value(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("AVHealth"));
    CHECK_EQ(fields.fullName, std::string("Health"));
    CHECK(fields.hasDescription);
    CHECK_EQ(fields.description, std::string("Your general well-being."));
    CHECK_EQ(fields.icon, std::string("Interface\\Icons\\health.dds"));
    CHECK_EQ(fields.abbreviation, std::string("HP"));

    // The AVIF record carries no DATA block; the runtime tail starts at its constructor defaults.
    CHECK_EQ(fields.data.flags, 0u);
    CHECK_EQ(static_cast<unsigned>(fields.data.section), 0u);
    CHECK(!fields.data.hasDerivedValueFunction);
    CHECK(!fields.data.hasMappingFunction);
    CHECK(!fields.data.hasModifiedCallback);
    CHECK_EQ(fields.data.dependentCount, 0);
    for (const auto value : fields.data.dependentValues)
        CHECK_EQ(value, 77);
    CHECK_EQ(fields.data.enumCount, 0);
    CHECK(fields.data.enumNames[0].empty());
}

TEST_CASE(decode_actor_value_keeps_empty_desc_and_abbreviation)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DESC", {0});
    put_tag(payload, "ANAM", {});

    const auto fields = decode_actor_value(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.hasDescription);
    CHECK(fields.description.empty());
    CHECK(fields.abbreviation.empty());
}

TEST_CASE(actor_value_info_defaults_match_the_reference_constructor)
{
    ActorValueInfo info;
    CHECK_EQ(info.form_type(), 89u);
    CHECK(info.editor_id().empty());
    CHECK(info.full_name().empty());
    CHECK(!info.has_description());
    CHECK(info.description().empty());
    CHECK(info.icon().empty());
    CHECK(info.abbreviation().empty());
    CHECK_EQ(info.flags(), 0u);
    CHECK(!info.is_flag_set(0x8000u));
    CHECK(info.is_attribute());
    CHECK(!info.is_skill());
    CHECK_EQ(info.data().dependentValues[0], 77);
    CHECK_EQ(info.data().dependentValues[14], 77);
}

TEST_CASE(actor_value_info_preserves_the_runtime_data_block)
{
    ActorValueFields fields;
    fields.data.flags = 0x8009;
    fields.data.section = ActorValueSection::Skill;
    fields.data.hasDerivedValueFunction = true;
    fields.data.hasModifiedCallback = true;
    fields.data.dependentCount = 2;
    fields.data.dependentValues[0] = 12; // ActionPoints
    fields.data.dependentValues[1] = 13; // CarryWeight
    fields.data.enumCount = 1;
    fields.data.enumNames[0] = "Neutral";

    ActorValueInfo info(std::move(fields));
    CHECK_EQ(info.form_type(), 89u);
    CHECK_EQ(info.data().flags, 0x8009u);
    CHECK(info.is_flag_set(0x8000u));
    CHECK(info.is_skill());
    CHECK(!info.is_attribute());
    CHECK(info.data().hasDerivedValueFunction);
    CHECK(!info.data().hasMappingFunction);
    CHECK(info.data().hasModifiedCallback);
    CHECK_EQ(info.data().dependentCount, 2);
    CHECK_EQ(info.data().dependentValues[0], 12);
    CHECK_EQ(info.data().dependentValues[1], 13);
    CHECK_EQ(info.data().dependentValues[2], 77);
    CHECK_EQ(info.data().enumCount, 1);
    CHECK_EQ(info.data().enumNames[0], std::string("Neutral"));
}

TEST_CASE(actor_value_rejects_short_fixed_size_chunks)
{
    for (const auto width : {0, 11})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>(static_cast<std::size_t>(width), 0));
        CHECK(!decode_actor_value(payload.data(), payload.size()).error.empty());
    }

    // A 12-byte OBND is accepted even though AVIF stores no bound data.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    CHECK(decode_actor_value(payload.data(), payload.size()).error.empty());
}

TEST_CASE(actor_value_constructs_through_factory_as_type_89)
{
    register_actor_value_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("AVSmallGuns"));
    put_tag(payload, "FULL", text("Small Guns"));
    put_tag(payload, "ICON", text("Interface\\Icons\\smallguns.dds"));
    put_tag(payload, "ANAM", text("SG"));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    auto* form = construct_form(ActorValueInfo::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 89u);

    auto* info = static_cast<ActorValueInfo*>(form);
    CHECK_EQ(info->editor_id(), std::string("AVSmallGuns"));
    CHECK_EQ(info->full_name(), std::string("Small Guns"));
    CHECK_EQ(info->icon(), std::string("Interface\\Icons\\smallguns.dds"));
    CHECK_EQ(info->abbreviation(), std::string("SG"));
    CHECK(info->is_attribute());
    CHECK_EQ(info->data().dependentValues[0], 77);
    form->~FormBase();
}

TEST_CASE(actor_value_factory_rejects_short_obnd)
{
    register_actor_value_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    auto* form = construct_form(ActorValueInfo::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form == nullptr);
    CHECK(error != nullptr);
}
