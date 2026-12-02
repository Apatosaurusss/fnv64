#include "form_factory.hpp"
#include "tes_quest.hpp"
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
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32(out, bits);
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

std::vector<std::uint8_t> u32(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

std::vector<std::uint8_t> f32(float value)
{
    std::vector<std::uint8_t> data;
    put_f32(data, value);
    return data;
}

// The 8-byte QuestData block: flags, priority, two unused bytes, delay time.
std::vector<std::uint8_t> quest_data(std::uint8_t flags, std::uint8_t priority, float delay)
{
    std::vector<std::uint8_t> data{flags, priority, 0, 0};
    put_f32(data, delay);
    return data;
}

// INDX: stage index and done flag, normally two bytes.
std::vector<std::uint8_t> index(std::uint8_t stage, bool done)
{
    return {stage, static_cast<std::uint8_t>(done ? 1 : 0)};
}

// QSTA: target reference FormID and done flag, eight bytes.
std::vector<std::uint8_t> target(std::uint32_t reference, std::uint32_t done)
{
    std::vector<std::uint8_t> data;
    put_u32(data, reference);
    put_u32(data, done);
    return data;
}
} // namespace

TEST_CASE(decode_quest_reads_flags_priority_and_delay)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TheWholeGang"));
    put_tag(payload, "FULL", text("The Whole Gang"));
    put_tag(payload, "DATA", quest_data(0x31, 0x37, 2.5f));

    const auto fields = decode_quest(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("TheWholeGang"));
    CHECK_EQ(fields.fullName, std::string("The Whole Gang"));
    CHECK_EQ(fields.data.flags, 0x31);
    CHECK_EQ(fields.data.priority, 0x37);
    CHECK_EQ(fields.data.delayTime, 2.5f);

    TESQuest quest(fields);
    CHECK_EQ(quest.form_type(), TESQuest::kFormType);
    CHECK_EQ(quest.editor_id(), std::string("TheWholeGang"));
    CHECK_EQ(quest.full_name(), std::string("The Whole Gang"));
    CHECK_EQ(quest.flags(), 0x31);
    CHECK_EQ(quest.priority(), 0x37);
    CHECK_EQ(quest.delay_time(), 2.5f);
    CHECK(quest.is_enabled());          // 0x01
    CHECK(!quest.is_completed());       // 0x02
    CHECK(quest.starts_enabled());      // 0x10
    CHECK(!quest.is_failed());          // 0x40
}

TEST_CASE(decode_quest_keeps_stage_item_and_objective_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("BoulderCity"));
    put_tag(payload, "INDX", index(10, true));
    put_tag(payload, "QSDT", {1});
    put_tag(payload, "NAM0", u32(0x00000100));
    put_tag(payload, "CNAM", {});
    put_tag(payload, "QSDT", {2});
    put_tag(payload, "INDX", index(20, false));
    put_tag(payload, "QSDT", {3});
    put_tag(payload, "QOBJ", u32(7));
    put_tag(payload, "NNAM", text("Find the chip"));
    put_tag(payload, "QSTA", target(0x00000200, 1));
    put_tag(payload, "QSTA", target(0x00000201, 0));

    const auto fields = decode_quest(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.stages.size(), std::size_t{2});

    const QuestStage& first = fields.stages[0];
    CHECK_EQ(first.index, 10);
    CHECK(first.done);
    CHECK_EQ(first.items.size(), std::size_t{2});
    CHECK_EQ(first.items[0].index, 0);
    CHECK_EQ(first.items[0].flags, 1);
    CHECK_EQ(first.items[0].nextQuest, 0x00000100u);
    CHECK(first.items[0].hasLogEntry);
    CHECK_EQ(first.items[1].index, 1);
    CHECK_EQ(first.items[1].flags, 2);
    CHECK_EQ(first.items[1].nextQuest, 0u);
    CHECK(!first.items[1].hasLogEntry);

    const QuestStage& second = fields.stages[1];
    CHECK_EQ(second.index, 20);
    CHECK(!second.done);
    CHECK_EQ(second.items.size(), std::size_t{1});
    // The counter is record-wide: the second stage continues at 2.
    CHECK_EQ(second.items[0].index, 2);
    CHECK_EQ(second.items[0].flags, 3);

    CHECK_EQ(fields.objectives.size(), std::size_t{1});
    const QuestObjective& objective = fields.objectives[0];
    CHECK_EQ(objective.index, 7u);
    CHECK_EQ(objective.displayText, std::string("Find the chip"));
    CHECK_EQ(objective.targets.size(), std::size_t{2});
    CHECK_EQ(objective.targets[0].reference, 0x00000200u);
    CHECK_EQ(objective.targets[0].done, 1u);
    CHECK_EQ(objective.targets[1].reference, 0x00000201u);
    CHECK_EQ(objective.targets[1].done, 0u);

    TESQuest quest(fields);
    CHECK_EQ(quest.stage_count(), std::size_t{2});
    CHECK(quest.stage(0) != nullptr);
    CHECK(quest.stage(2) == nullptr);
    CHECK_EQ(quest.stage(1)->items[0].index, 2);
    CHECK_EQ(quest.objective_count(), std::size_t{1});
    CHECK(quest.objective(0) != nullptr);
    CHECK(quest.objective(1) == nullptr);
    CHECK_EQ(quest.objective(0)->targets[1].reference, 0x00000201u);
}

TEST_CASE(decode_quest_defaults_match_the_constructor)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Bare"));

    const auto fields = decode_quest(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Bare"));
    CHECK(fields.fullName.empty());
    // ResetFormData 0x0060c740 calls SetEnabled(true), so bit 0x01 is the constructor default.
    CHECK_EQ(fields.data.flags, QuestData::kDefaultFlags);
    CHECK_EQ(fields.data.flags, 0x01);
    CHECK_EQ(fields.data.priority, 0);
    CHECK_EQ(fields.data.delayTime, 0.0f);
    CHECK(fields.stages.empty());
    CHECK(fields.objectives.empty());

    TESQuest quest;
    CHECK_EQ(quest.form_type(), TESQuest::kFormType);
    CHECK(quest.editor_id().empty());
    CHECK(quest.full_name().empty());
    CHECK_EQ(quest.flags(), 0x01);
    CHECK(quest.is_enabled());
    CHECK_EQ(quest.priority(), 0);
    CHECK_EQ(quest.delay_time(), 0.0f);
    CHECK_EQ(quest.stage_count(), std::size_t{0});
    CHECK_EQ(quest.objective_count(), std::size_t{0});
}

TEST_CASE(decode_quest_zero_fills_short_data)
{
    {
        // DATA is the 8-byte QuestData block; a short chunk keeps its leading bytes and zero-fills the rest.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {0x31, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00});
        const auto fields = decode_quest(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.data.flags, 0x31);
        CHECK_EQ(fields.data.priority, 0x07);
        CHECK_EQ(fields.data.delayTime, 0.0f);
    }
    {
        // Retail QUST carries exactly this shape.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {0x01, 0x02});
        const auto fields = decode_quest(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.data.flags, 0x01);
        CHECK_EQ(fields.data.priority, 0x02);
        CHECK_EQ(fields.data.delayTime, 0.0f);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "INDX", {1});
        CHECK(!decode_quest(payload.data(), payload.size()).error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "INDX", index(1, false));
        put_tag(payload, "QSDT", {});
        CHECK(!decode_quest(payload.data(), payload.size()).error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "INDX", index(1, false));
        put_tag(payload, "QSDT", {1});
        put_tag(payload, "NAM0", {1, 2, 3});
        CHECK(!decode_quest(payload.data(), payload.size()).error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "QOBJ", {1, 2, 3});
        CHECK(!decode_quest(payload.data(), payload.size()).error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "QSTA", {1, 2, 3, 4, 5, 6, 7});
        CHECK(!decode_quest(payload.data(), payload.size()).error.empty());
    }
}

TEST_CASE(quest_constructs_through_the_factory)
{
    register_quest_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryQuest"));
    put_tag(payload, "FULL", text("Factory Quest"));
    put_tag(payload, "DATA", quest_data(0x11, 20, 1.25f));
    put_tag(payload, "INDX", index(30, false));
    put_tag(payload, "QSDT", {1});
    put_tag(payload, "NAM0", u32(0x00000123));
    put_tag(payload, "QOBJ", u32(4));
    put_tag(payload, "NNAM", text("Reach the dam"));
    put_tag(payload, "QSTA", target(0x00000400, 1));
    put_tag(payload, "ZZZZ", {0x55, 0x66});   // unknown tag is skipped

    alignas(FormBase) unsigned char memory[4096] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(TESQuest::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 71u);

    auto* quest = static_cast<TESQuest*>(form);
    CHECK_EQ(quest->editor_id(), std::string("FactoryQuest"));
    CHECK_EQ(quest->full_name(), std::string("Factory Quest"));
    CHECK_EQ(quest->flags(), 0x11);
    CHECK_EQ(quest->priority(), 20);
    CHECK_EQ(quest->delay_time(), 1.25f);
    CHECK_EQ(quest->stage_count(), std::size_t{1});
    CHECK_EQ(quest->stage(0)->index, 30);
    CHECK_EQ(quest->stage(0)->items.size(), std::size_t{1});
    CHECK_EQ(quest->stage(0)->items[0].index, 0);
    CHECK_EQ(quest->stage(0)->items[0].flags, 1);
    CHECK_EQ(quest->stage(0)->items[0].nextQuest, 0x00000123u);
    CHECK_EQ(quest->objective_count(), std::size_t{1});
    CHECK_EQ(quest->objective(0)->index, 4u);
    CHECK_EQ(quest->objective(0)->displayText, std::string("Reach the dam"));
    CHECK_EQ(quest->objective(0)->targets.size(), std::size_t{1});
    CHECK_EQ(quest->objective(0)->targets[0].reference, 0x00000400u);
    form->~FormBase();

    // A subrecord header that declares 8 bytes but supplies 3 is broken framing, not a short chunk.
    std::vector<std::uint8_t> malformed{'D', 'A', 'T', 'A', 0x08, 0x00, 0x01, 0x02, 0x00};
    alignas(FormBase) unsigned char badMemory[512] = {};
    const char* badError = nullptr;
    CHECK(construct_form(TESQuest::kFormType, badMemory, malformed.data(), malformed.size(), &badError) == nullptr);
    CHECK(badError != nullptr);
}
