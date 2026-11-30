#include "form_factory.hpp"
#include "tes_impact_data_set.hpp"
#include "test_support.hpp"

#include <cstddef>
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

// One IPDS DATA entry: material type byte followed by the impact FormID, in file order.
void put_mapping(std::vector<std::uint8_t>& out, std::uint8_t materialType, std::uint32_t impactData)
{
    out.push_back(materialType);
    put_u32(out, impactData);
}
} // namespace

TEST_CASE(decode_impact_set_reads_mappings_in_record_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyImpactSet"));

    std::vector<std::uint8_t> first;
    put_mapping(first, 0, 0x00000101);   // stone
    put_mapping(first, 4, 0x00000102);   // metal
    put_mapping(first, 11, 0x00000103);  // organic glow
    put_tag(payload, "DATA", first);

    // No case in BGSImpactDataSet::Load, so this must not disturb the decoded table.
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));

    std::vector<std::uint8_t> second;
    put_mapping(second, 8, 0x00000104);  // water
    put_tag(payload, "DATA", second);

    const auto fields = decode_impact_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyImpactSet"));
    CHECK_EQ(fields.mappings.size(), 4u);

    CHECK_EQ(fields.mappings[0].materialType, 0u);
    CHECK_EQ(fields.mappings[0].impactData, 0x00000101u);
    CHECK_EQ(fields.mappings[1].materialType, 4u);
    CHECK_EQ(fields.mappings[1].impactData, 0x00000102u);
    CHECK_EQ(fields.mappings[2].materialType, 11u);
    CHECK_EQ(fields.mappings[2].impactData, 0x00000103u);
    CHECK_EQ(fields.mappings[3].materialType, 8u);
    CHECK_EQ(fields.mappings[3].impactData, 0x00000104u);
}

TEST_CASE(impact_set_defaults_are_an_empty_table)
{
    const auto fields = decode_impact_set(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.mappings.empty());

    // The default object is type 95 with an empty editor ID and no material mappings.
    BGSImpactDataSet form;
    CHECK_EQ(form.form_type(), 95u);
    CHECK(form.editor_id().empty());
    CHECK(form.mappings().empty());
}

TEST_CASE(decode_impact_set_rejects_a_short_data_entry)
{
    // 4 bytes is a material byte plus a truncated FormID; 7 and 13 also end mid-entry.
    for (const std::size_t size : {std::size_t{4}, std::size_t{7}, std::size_t{13}})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", std::vector<std::uint8_t>(size, 0x11));

        const auto fields = decode_impact_set(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("DATA") != std::string::npos);
        CHECK(fields.mappings.empty());
    }
}

TEST_CASE(decode_impact_set_rejects_a_short_obnd)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(11, 0));

    const auto fields = decode_impact_set(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);
}

TEST_CASE(impact_set_constructs_through_the_factory)
{
    register_impact_set_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryImpactSet"));

    std::vector<std::uint8_t> data;
    put_mapping(data, 2, 0x0000abcd);  // grass
    put_mapping(data, 9, 0x0000abce);  // hollow metal
    put_tag(payload, "DATA", data);

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(95, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 95u);

    auto* impactSet = static_cast<BGSImpactDataSet*>(form);
    CHECK_EQ(impactSet->editor_id(), std::string("FactoryImpactSet"));
    CHECK_EQ(impactSet->mappings().size(), 2u);
    CHECK_EQ(impactSet->mappings()[0].materialType, 2u);
    CHECK_EQ(impactSet->mappings()[0].impactData, 0x0000abcdu);
    CHECK_EQ(impactSet->mappings()[1].materialType, 9u);
    CHECK_EQ(impactSet->mappings()[1].impactData, 0x0000abceu);
    form->~FormBase();
}

TEST_CASE(impact_set_factory_refuses_a_malformed_record)
{
    register_impact_set_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0, 1, 2});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(95, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
