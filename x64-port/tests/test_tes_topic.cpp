#include "form_factory.hpp"
#include "tes_topic.hpp"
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

std::vector<std::uint8_t> i32(std::int32_t value)
{
    return u32(static_cast<std::uint32_t>(value));
}

std::vector<std::uint8_t> f32(float value)
{
    std::vector<std::uint8_t> data;
    put_f32(data, value);
    return data;
}
} // namespace

TEST_CASE(decode_topic_reads_type_flags_and_category)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultTopic"));
    put_tag(payload, "FULL", text("Vault 101"));
    // Conversation, Rumors | Top-level.
    put_tag(payload, "DATA", {0x01, 0x03});
    put_tag(payload, "PNAM", f32(75.5f));
    put_tag(payload, "TDUM", text("I should get going."));
    put_tag(payload, "XIDX", i32(-3));

    const auto fields = decode_topic(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("VaultTopic"));
    CHECK_EQ(fields.fullName, std::string("Vault 101"));
    CHECK_EQ(fields.type, 1);
    CHECK_EQ(fields.flags, 3);
    CHECK_EQ(static_cast<std::uint8_t>(DialogueCategory::conversation), fields.type);
    CHECK_EQ(fields.priority, 75.5f);
    CHECK_EQ(fields.dummyPrompt, std::string("I should get going."));
    CHECK_EQ(fields.journalIndex, -3);

    TESTopic topic(fields);
    CHECK_EQ(topic.form_type(), TESTopic::kFormType);
    CHECK_EQ(topic.type(), 1);
    CHECK_EQ(topic.flags(), 3);
    CHECK(topic.category() == DialogueCategory::conversation);
    CHECK(topic.is_rumors());
    CHECK(topic.is_top_level());
    CHECK_EQ(topic.priority(), 75.5f);
    CHECK_EQ(topic.journal_index(), -3);
}

TEST_CASE(decode_topic_reads_quest_info_links)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Links"));
    // First QSTI run with two INFO links: the first has an INFX, the second does not.
    put_tag(payload, "QSTI", u32(0x00000100));
    put_tag(payload, "INFC", u32(0x00000200));
    put_tag(payload, "INFX", i32(3));
    put_tag(payload, "INFC", u32(0x00000201));
    // Second QSTI run.
    put_tag(payload, "QSTI", u32(0x00000101));
    put_tag(payload, "INFC", u32(0x00000202));
    put_tag(payload, "INFX", i32(-1));
    // A later QSTI for the first quest selects the existing run instead of adding a second one.
    put_tag(payload, "QSTI", u32(0x00000100));
    put_tag(payload, "INFC", u32(0x00000203));

    const auto fields = decode_topic(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.questInfos.size(), std::size_t{2});

    CHECK_EQ(fields.questInfos[0].quest, 0x00000100u);
    CHECK_EQ(fields.questInfos[0].links.size(), std::size_t{3});
    CHECK_EQ(fields.questInfos[0].links[0].info, 0x00000200u);
    CHECK_EQ(fields.questInfos[0].links[0].desiredIndex, 3);
    CHECK_EQ(fields.questInfos[0].links[1].info, 0x00000201u);
    CHECK_EQ(fields.questInfos[0].links[1].desiredIndex, -1);
    CHECK_EQ(fields.questInfos[0].links[2].info, 0x00000203u);
    CHECK_EQ(fields.questInfos[0].links[2].desiredIndex, -1);

    CHECK_EQ(fields.questInfos[1].quest, 0x00000101u);
    CHECK_EQ(fields.questInfos[1].links.size(), std::size_t{1});
    CHECK_EQ(fields.questInfos[1].links[0].desiredIndex, -1);

    TESTopic topic(fields);
    CHECK_EQ(topic.quest_info_count(), std::size_t{2});
    CHECK(topic.quest_info(0) != nullptr);
    CHECK_EQ(topic.quest_info(0)->links.size(), std::size_t{3});
    CHECK(topic.quest_info(2) == nullptr);
}

TEST_CASE(decode_topic_collapses_a_duplicate_info_link)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "QSTI", u32(0x00000100));
    put_tag(payload, "INFC", u32(0x00000200));
    put_tag(payload, "INFX", i32(1));
    // The same QSTI/INFC pair again: INFX moves the index to the earlier link and drops the new duplicate.
    put_tag(payload, "QSTI", u32(0x00000100));
    put_tag(payload, "INFC", u32(0x00000200));
    put_tag(payload, "INFX", i32(2));

    const auto fields = decode_topic(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.questInfos.size(), std::size_t{1});
    CHECK_EQ(fields.questInfos[0].links.size(), std::size_t{1});
    CHECK_EQ(fields.questInfos[0].links[0].info, 0x00000200u);
    CHECK_EQ(fields.questInfos[0].links[0].desiredIndex, 2);

    // INFC/INFX before any QSTI have no owner and are dropped.
    std::vector<std::uint8_t> orphan;
    put_tag(orphan, "INFC", u32(0x00000200));
    put_tag(orphan, "INFX", i32(9));
    const auto orphanFields = decode_topic(orphan.data(), orphan.size());
    CHECK(orphanFields.error.empty());
    CHECK(orphanFields.questInfos.empty());
}

TEST_CASE(decode_topic_defaults_match_the_constructor)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Bare"));

    const auto fields = decode_topic(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Bare"));
    CHECK(fields.fullName.empty());
    CHECK(fields.dummyPrompt.empty());
    CHECK_EQ(fields.type, 0);
    CHECK_EQ(fields.flags, 0);
    CHECK_EQ(fields.priority, TopicFields::kDefaultPriority);
    CHECK_EQ(fields.journalIndex, 0);
    CHECK(fields.questInfos.empty());

    TESTopic topic;
    CHECK_EQ(topic.form_type(), TESTopic::kFormType);
    CHECK(topic.editor_id().empty());
    CHECK(topic.full_name().empty());
    CHECK(topic.dummy_prompt().empty());
    CHECK_EQ(topic.type(), 0);
    CHECK_EQ(topic.flags(), 0);
    CHECK(topic.category() == DialogueCategory::topic);
    CHECK(!topic.is_rumors());
    CHECK(!topic.is_top_level());
    CHECK_EQ(topic.priority(), 50.0f);
    CHECK_EQ(topic.journal_index(), 0);
    CHECK_EQ(topic.quest_info_count(), std::size_t{0});
}

TEST_CASE(decode_topic_zero_fills_a_short_data_chunk)
{
    {
        // Retail FalloutNV.esm DIAL records carry a one-byte DATA: the type is set and the flags stay zero.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {0x01});
        const auto fields = decode_topic(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.type, 1);
        CHECK_EQ(fields.flags, 0);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {});
        const auto fields = decode_topic(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.type, 0);
        CHECK_EQ(fields.flags, 0);
    }
    // The other fixed-size readers reject short chunks too.
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PNAM", {1, 2, 3});
        CHECK(!decode_topic(payload.data(), payload.size()).error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "QSTI", {1, 2, 3});
        CHECK(!decode_topic(payload.data(), payload.size()).error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "INFC", {1, 2, 3});
        CHECK(!decode_topic(payload.data(), payload.size()).error.empty());
    }
}

TEST_CASE(decode_topic_skips_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Unknowns"));
    put_tag(payload, "ZZZZ", {0xde, 0xad, 0xbe, 0xef});
    // QNAM is not in FNV's DIAL record or in the reference Load switch, so it is just an unknown tag.
    put_tag(payload, "QNAM", u32(0x00012345));
    put_tag(payload, "DATA", {0x00, 0x02});

    const auto fields = decode_topic(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Unknowns"));
    CHECK_EQ(fields.type, 0);
    CHECK_EQ(fields.flags, 2);
    CHECK_EQ(fields.priority, TopicFields::kDefaultPriority);
}

TEST_CASE(topic_constructs_through_the_factory)
{
    register_topic_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryTopic"));
    put_tag(payload, "FULL", text("Factory Topic"));
    put_tag(payload, "DATA", {0x02, 0x01});
    put_tag(payload, "PNAM", f32(10.0f));
    put_tag(payload, "TDUM", text("Hmm."));
    put_tag(payload, "XIDX", i32(7));
    put_tag(payload, "QSTI", u32(0x00000100));
    put_tag(payload, "INFC", u32(0x00000200));
    put_tag(payload, "INFX", i32(1));
    put_tag(payload, "ZZZZ", {0x55, 0x66});

    alignas(FormBase) unsigned char memory[2048] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(69, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 69u);

    auto* topic = static_cast<TESTopic*>(form);
    CHECK_EQ(topic->editor_id(), std::string("FactoryTopic"));
    CHECK_EQ(topic->full_name(), std::string("Factory Topic"));
    CHECK_EQ(topic->type(), 2);
    CHECK_EQ(topic->flags(), 1);
    CHECK(topic->category() == DialogueCategory::combat);
    CHECK(topic->is_rumors());
    CHECK(!topic->is_top_level());
    CHECK_EQ(topic->priority(), 10.0f);
    CHECK_EQ(topic->dummy_prompt(), std::string("Hmm."));
    CHECK_EQ(topic->journal_index(), 7);
    CHECK_EQ(topic->quest_info_count(), std::size_t{1});
    CHECK_EQ(topic->quest_info(0)->links.size(), std::size_t{1});
    CHECK_EQ(topic->quest_info(0)->links[0].info, 0x00000200u);
    CHECK_EQ(topic->quest_info(0)->links[0].desiredIndex, 1);
    form->~FormBase();
}

TEST_CASE(topic_factory_refuses_a_malformed_record)
{
    register_topic_form();

    // A subrecord header that declares four bytes but supplies one is broken framing, not a short chunk.
    std::vector<std::uint8_t> payload{'D', 'A', 'T', 'A', 0x04, 0x00, 0x01};

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(69, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
