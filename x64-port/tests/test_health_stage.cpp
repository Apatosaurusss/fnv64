#include "form_factory.hpp"
#include "form_type.hpp"
#include "tes_health_stage.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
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

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> data;
    for (const auto value : {-1, -2, -3, 10, 20, 30})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

std::vector<std::uint8_t> stage_data(std::uint32_t value, std::uint32_t spell)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    put_u32(data, spell);
    return data;
}

std::uint32_t fourcc(const char* text)
{
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(text[0])) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(text[1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(text[2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(text[3])) << 24);
}

struct StageType
{
    std::uint8_t type;
    const char* signature;
};

const StageType kStageTypes[] = {
    {90, "RADS"},
    {118, "DEHY"},
    {119, "HUNG"},
    {120, "SLPD"},
};
} // namespace

TEST_CASE(health_stage_types_match_the_form_type_table)
{
    for (const auto& stage : kStageTypes)
    {
        CHECK_EQ(form_type::signature(stage.type), fourcc(stage.signature));
        CHECK_EQ(form_type::from_signature(fourcc(stage.signature)), stage.type);
        CHECK_EQ(std::string(form_type::name(stage.type)), std::string(stage.signature));
    }

    // The table values the factory relies on.
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("RADS")), 90u);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("DEHY")), 118u);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("HUNG")), 119u);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("SLPD")), 120u);
}

TEST_CASE(decode_health_stage_reads_edid_obnd_and_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("StageRecord"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "DATA", stage_data(7, 0x00123456));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));

    const auto fields = decode_health_stage(payload.data(), payload.size(), "RADS");
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("StageRecord"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[1], -2);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 10);
    CHECK_EQ(fields.bounds.max[1], 20);
    CHECK_EQ(fields.bounds.max[2], 30);
    CHECK_EQ(fields.data.stage_value(), 7u);
    CHECK_EQ(fields.data.spell_form_id(), 0x00123456u);
}

TEST_CASE(decode_health_stage_defaults_without_the_record_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(3, 0));

    const auto fields = decode_health_stage(payload.data(), payload.size(), "HUNG");
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.data.stage_value(), 0u);
    CHECK_EQ(fields.data.spell_form_id(), 0u);
    for (const auto byte : fields.data.wire)
        CHECK_EQ(byte, 0u);
}

TEST_CASE(decode_health_stage_zero_fills_a_short_data_chunk)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", std::vector<std::uint8_t>{0x07, 0x00, 0x00});

        const auto fields = decode_health_stage(payload.data(), payload.size(), "DEHY");
        CHECK(fields.error.empty());
        CHECK_EQ(fields.data.stage_value(), 7u);
        CHECK_EQ(fields.data.spell_form_id(), 0u);
        // The three bytes that were present occupy the low bytes of the first word; the tail stays zero.
        CHECK_EQ(fields.data.wire[3], 0u);
        for (std::size_t i = 4; i < fields.data.wire.size(); ++i)
            CHECK_EQ(fields.data.wire[i], 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", std::vector<std::uint8_t>{});

        const auto fields = decode_health_stage(payload.data(), payload.size(), "SLPD");
        CHECK(fields.error.empty());
        CHECK_EQ(fields.data.stage_value(), 0u);
        CHECK_EQ(fields.data.spell_form_id(), 0u);
        for (const auto byte : fields.data.wire)
            CHECK_EQ(byte, 0u);
    }
}

TEST_CASE(decode_health_stage_truncates_an_overlong_data_chunk)
{
    auto data = stage_data(11, 0x0000beef);
    data.insert(data.end(), {0xaa, 0xbb, 0xcc, 0xdd});

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", data);

    const auto fields = decode_health_stage(payload.data(), payload.size(), "RADS");
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.stage_value(), 11u);
    CHECK_EQ(fields.data.spell_form_id(), 0x0000beefu);
    CHECK_EQ(fields.data.wire.size(), HealthStageData::kWireSize);
}

TEST_CASE(decode_health_stage_rejects_a_short_obnd)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));

    const auto fields = decode_health_stage(payload.data(), payload.size(), "HUNG");
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("HUNG") != std::string::npos);
    CHECK(fields.error.find("OBND") != std::string::npos);
}

TEST_CASE(health_stage_forms_construct_through_the_factory)
{
    register_health_stage_forms();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("StageRecord"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "DATA", stage_data(3, 0x0001abcd));

    for (const auto& stage : kStageTypes)
    {
        CHECK_EQ(port_form_size(stage.type), sizeof(HealthStageForm));
        CHECK(form_constructor(stage.type) != nullptr);

        alignas(FormBase) unsigned char memory[512] = {};
        const char* error = nullptr;
        FormBase* form = construct_form(stage.type, memory, payload.data(), payload.size(), &error);
        CHECK(form != nullptr);
        CHECK(error == nullptr);
        CHECK_EQ(form->form_type(), stage.type);

        auto* healthStage = static_cast<HealthStageForm*>(form);
        CHECK_EQ(healthStage->editor_id(), std::string("StageRecord"));
        CHECK(healthStage->bounds().present);
        CHECK_EQ(healthStage->stage_value(), 3u);
        CHECK_EQ(healthStage->spell_form_id(), 0x0001abcdu);
        form->~FormBase();
    }
}

TEST_CASE(health_stage_factory_refuses_a_malformed_record)
{
    register_health_stage_forms();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Broken"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));

    for (const auto& stage : kStageTypes)
    {
        alignas(FormBase) unsigned char memory[512] = {};
        const char* error = nullptr;
        CHECK(construct_form(stage.type, memory, payload.data(), payload.size(), &error) == nullptr);
        CHECK(error != nullptr);
    }
}

TEST_CASE(stage_editor_id_is_capped_at_the_reference_buffer)
{
    // GetChunkData(editorID, 0x200) keeps 0x1ff bytes and forces a NUL, so a 600-byte EDID decodes to 511 chars.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", std::vector<std::uint8_t>(600, 'A'));
    const auto fields = decode_health_stage(payload.data(), payload.size(), "RADS");
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId.size(), std::size_t{511});
}