#include "form_factory.hpp"
#include "tes_object_idle.hpp"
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

// IdleAnimationData as DATA stores it: two dwords, the uint16 at +0x04 little-endian.
std::vector<std::uint8_t> idle_data(std::uint8_t groupSection, std::uint8_t loopingMin, std::uint8_t loopingMax,
                                    std::uint16_t replayDelay, std::uint8_t idleFlags)
{
    std::vector<std::uint8_t> data{groupSection, loopingMin, loopingMax, 0};
    put_u16(data, replayDelay);
    data.push_back(idleFlags);
    data.push_back(0);
    return data;
}

// ANAM: parent idle then previous idle.
std::vector<std::uint8_t> idle_links(std::uint32_t parent, std::uint32_t previous)
{
    std::vector<std::uint8_t> data;
    put_u32(data, parent);
    put_u32(data, previous);
    return data;
}

std::vector<std::uint8_t> bounds(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                                 std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}
} // namespace

TEST_CASE(decode_idle_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("IdleStop"));
    put_tag(payload, "OBND", bounds(-2, -3, -4, 5, 6, 7));
    put_tag(payload, "MODL", text("idle\\idle_stop.kf"));
    put_tag(payload, "DATA", idle_data(3, 1, 5, 0x1234, 0x10));
    put_tag(payload, "CTDA", std::vector<std::uint8_t>(12, 0xcc));   // conditions, skipped
    put_tag(payload, "ANAM", idle_links(0x00010001, 0x00010002));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));    // no case in TESIdleForm::LoadForm

    const auto fields = decode_idle(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("IdleStop"));
    CHECK_EQ(fields.model, std::string("idle\\idle_stop.kf"));
    CHECK_EQ(fields.bounds.min[0], -2);
    CHECK_EQ(fields.bounds.min[1], -3);
    CHECK_EQ(fields.bounds.min[2], -4);
    CHECK_EQ(fields.bounds.max[0], 5);
    CHECK_EQ(fields.bounds.max[1], 6);
    CHECK_EQ(fields.bounds.max[2], 7);
    CHECK_EQ(fields.bounds.present, true);
    CHECK_EQ(fields.data.animationGroupSection, 3u);
    CHECK_EQ(fields.data.loopingMin, 1u);
    CHECK_EQ(fields.data.loopingMax, 5u);
    CHECK_EQ(fields.data.replayDelay, 0x1234u);
    CHECK_EQ(fields.data.idleFlags, 0x10u);
    CHECK_EQ(fields.parentIdle, 0x00010001u);
    CHECK_EQ(fields.previousIdle, 0x00010002u);
}

TEST_CASE(decode_idle_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("SpecialIdle"));

    const auto fields = decode_idle(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.data.animationGroupSection, 7u);   // ResetFormData's Special Idle
    CHECK_EQ(fields.data.loopingMin, 0u);
    CHECK_EQ(fields.data.loopingMax, 0u);
    CHECK_EQ(fields.data.replayDelay, 0u);
    CHECK_EQ(fields.data.idleFlags, 0u);
    CHECK_EQ(fields.parentIdle, 0u);
    CHECK_EQ(fields.previousIdle, 0u);

    // The default object is type 72 with the same ResetFormData state.
    TESIdleForm form;
    CHECK_EQ(form.form_type(), 72u);
    CHECK(form.editor_id().empty());
    CHECK_EQ(form.idle_data().animationGroupSection, 7u);
    CHECK_EQ(form.parent_idle(), 0u);
}

TEST_CASE(decode_idle_rejects_short_obnd_and_anam)
{
    // OBND reads 12 bytes and ANAM 8; one byte less is a malformed record.
    struct ShortChunk
    {
        const char* tag;
        std::size_t size;
    };
    for (const auto& shorter : {ShortChunk{"OBND", 11}, ShortChunk{"ANAM", 4}})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, shorter.tag, std::vector<std::uint8_t>(shorter.size, 0));

        const auto fields = decode_idle(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(shorter.tag) != std::string::npos);
    }
}

TEST_CASE(decode_idle_zero_fills_a_short_data_chunk)
{
    // TESFile::GetChunkData zero-fills the 8-byte destination and copies min(size, 8), so a four-byte DATA chunk
    // keeps its leading bytes and leaves the tail zero.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x07, 0x01, 0x02, 0x03});

    const auto fields = decode_idle(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.animationGroupSection, 7u);
    CHECK_EQ(fields.data.loopingMin, 1u);
    CHECK_EQ(fields.data.loopingMax, 2u);
    CHECK_EQ(fields.data.unknown03, 3u);
    CHECK_EQ(fields.data.replayDelay, 0u);
    CHECK_EQ(fields.data.idleFlags, 0u);
    CHECK_EQ(fields.data.unknown07, 0u);
}

TEST_CASE(idle_constructs_through_the_factory)
{
    register_idle_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("IdleStop"));
    put_tag(payload, "MODL", text("idle\\idle_stop.kf"));
    put_tag(payload, "DATA", idle_data(20, 2, 4, 0x00ff, 0x01));
    put_tag(payload, "ANAM", idle_links(0x00020001, 0x00020002));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(72, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 72u);

    auto* idle = static_cast<TESIdleForm*>(form);
    CHECK_EQ(idle->editor_id(), std::string("IdleStop"));
    CHECK_EQ(idle->model(), std::string("idle\\idle_stop.kf"));
    CHECK_EQ(idle->animation_group_section(), 20u);
    CHECK_EQ(idle->looping_min(), 2u);
    CHECK_EQ(idle->looping_max(), 4u);
    CHECK_EQ(idle->replay_delay(), 0x00ffu);
    CHECK_EQ(idle->idle_flags(), 0x01u);
    CHECK_EQ(idle->parent_idle(), 0x00020001u);
    CHECK_EQ(idle->previous_idle(), 0x00020002u);
    form->~FormBase();
}

TEST_CASE(idle_factory_refuses_a_malformed_record)
{
    register_idle_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "ANAM", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(72, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
