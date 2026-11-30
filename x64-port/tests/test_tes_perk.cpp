#include "form_factory.hpp"
#include "tes_perk.hpp"
#include "test_support.hpp"

#include <array>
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

std::vector<std::uint8_t> form_id(std::uint32_t id)
{
    std::vector<std::uint8_t> data;
    put_u32(data, id);
    return data;
}

// A distinguishable 28-byte TESConditionItem image, not decoded by the port.
std::vector<std::uint8_t> condition_blob(std::uint8_t seed)
{
    std::vector<std::uint8_t> data;
    for (std::size_t i = 0; i < 28; ++i)
        data.push_back(static_cast<std::uint8_t>(seed + i));
    return data;
}

bool same_tag(const std::array<char, 4>& actual, const char* expected)
{
    return std::memcmp(actual.data(), expected, 4) == 0;
}

bool same_blob(const ConditionBlob& actual, const std::vector<std::uint8_t>& expected)
{
    return expected.size() == actual.size() && std::memcmp(actual.data(), expected.data(), actual.size()) == 0;
}

std::vector<std::uint8_t> quest_entry_data(std::uint32_t quest, std::uint8_t stage)
{
    std::vector<std::uint8_t> data;
    put_u32(data, quest);
    data.push_back(stage);
    data.insert(data.end(), 3, 0);
    return data;
}
} // namespace

TEST_CASE(decode_perk_reads_data_entries_and_conditions)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TestPerk"));
    put_tag(payload, "FULL", text("Test Perk"));
    put_tag(payload, "DESC", text("Does test things."));
    put_tag(payload, "ICON", text("interface\\icons\\perk.dds"));
    put_tag(payload, "DATA", {1, 7, 3, 1, 1}); // trait, level, rank count, playable, hidden
    put_tag(payload, "CTDA", condition_blob(0x10));
    put_tag(payload, "CTDA", condition_blob(0x20));
    put_tag(payload, "ZZZZ", {0xaa, 0xbb}); // unknown top-level tags are skipped

    put_tag(payload, "PRKE", {2, 2, 5}); // entry point, rank, priority
    put_tag(payload, "DATA", {20, 1, 1}); // entry point, function, condition count
    put_tag(payload, "PRKC", {0});
    put_tag(payload, "CTDA", condition_blob(0x30));
    put_tag(payload, "EPFT", {1});
    put_tag(payload, "EPFD", {0x11, 0x22, 0x33, 0x44});
    put_tag(payload, "PRKF", {});

    put_tag(payload, "PRKE", {0, 1, 4});
    put_tag(payload, "DATA", quest_entry_data(0x00012345u, 9));
    put_tag(payload, "PRKF", {});

    put_tag(payload, "PRKE", {1, 3, 2});
    put_tag(payload, "DATA", form_id(0x00054321u)); // ability SPEL
    put_tag(payload, "PRKF", {});

    const auto fields = decode_perk(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("TestPerk"));
    CHECK_EQ(fields.fullName, std::string("Test Perk"));
    CHECK_EQ(fields.description, std::string("Does test things."));
    CHECK_EQ(fields.icon, std::string("interface\\icons\\perk.dds"));

    CHECK_EQ(fields.data.trait, true);
    CHECK_EQ(fields.data.level, 7u);
    CHECK_EQ(fields.data.rankCount, 3u);
    CHECK_EQ(fields.data.playable, true);
    CHECK_EQ(fields.data.hidden, true);

    // Top-level CTDA stays in record order.
    CHECK_EQ(fields.conditions.size(), static_cast<std::size_t>(2));
    CHECK(same_blob(fields.conditions[0], condition_blob(0x10)));
    CHECK(same_blob(fields.conditions[1], condition_blob(0x20)));

    CHECK_EQ(fields.entries.size(), static_cast<std::size_t>(3));

    const PerkEntry& entryPoint = fields.entries[0];
    CHECK_EQ(entryPoint.type, 2u);
    CHECK_EQ(entryPoint.rank, 2u);
    CHECK_EQ(entryPoint.priority, 5u);
    CHECK_EQ(entryPoint.entryPoint, 20u);
    CHECK_EQ(entryPoint.function, 1u);
    CHECK_EQ(entryPoint.conditionCount, 1u);
    CHECK_EQ(entryPoint.form, 0u);
    CHECK_EQ(entryPoint.conditions.size(), static_cast<std::size_t>(1));
    CHECK(same_blob(entryPoint.conditions[0], condition_blob(0x30)));
    CHECK_EQ(entryPoint.chunks.size(), static_cast<std::size_t>(3));
    CHECK(same_tag(entryPoint.chunks[0].type, "PRKC"));
    CHECK_EQ(entryPoint.chunks[0].payload.size(), static_cast<std::size_t>(1));
    CHECK_EQ(entryPoint.chunks[0].payload[0], 0u);
    CHECK(same_tag(entryPoint.chunks[1].type, "EPFT"));
    CHECK_EQ(entryPoint.chunks[1].payload[0], 1u);
    CHECK(same_tag(entryPoint.chunks[2].type, "EPFD"));
    CHECK_EQ(entryPoint.chunks[2].payload.size(), static_cast<std::size_t>(4));
    CHECK_EQ(entryPoint.chunks[2].payload[3], 0x44u);

    const PerkEntry& quest = fields.entries[1];
    CHECK_EQ(quest.type, 0u);
    CHECK_EQ(quest.rank, 1u);
    CHECK_EQ(quest.priority, 4u);
    CHECK_EQ(quest.form, 0x00012345u);
    CHECK_EQ(quest.stage, 9u);
    CHECK(quest.conditions.empty());

    const PerkEntry& ability = fields.entries[2];
    CHECK_EQ(ability.type, 1u);
    CHECK_EQ(ability.rank, 3u);
    CHECK_EQ(ability.priority, 2u);
    CHECK_EQ(ability.form, 0x00054321u);
    CHECK(ability.conditions.empty());
}

TEST_CASE(decode_perk_accepts_legacy_data_and_leaves_missing_bytes_default)
{
    std::vector<std::uint8_t> shortData;
    put_tag(shortData, "DATA", {1, 5, 2}); // legacy trait/level/ranks
    const auto three = decode_perk(shortData.data(), shortData.size());
    CHECK(three.error.empty());
    CHECK_EQ(three.data.trait, true);
    CHECK_EQ(three.data.level, 5u);
    CHECK_EQ(three.data.rankCount, 2u);
    CHECK_EQ(three.data.playable, false);
    CHECK_EQ(three.data.hidden, false);

    std::vector<std::uint8_t> fourBytes;
    put_tag(fourBytes, "DATA", {0, 9, 4, 1}); // legacy plus playable
    const auto four = decode_perk(fourBytes.data(), fourBytes.size());
    CHECK(four.error.empty());
    CHECK_EQ(four.data.trait, false);
    CHECK_EQ(four.data.level, 9u);
    CHECK_EQ(four.data.rankCount, 4u);
    CHECK_EQ(four.data.playable, true);
    CHECK_EQ(four.data.hidden, false);
}

TEST_CASE(decode_perk_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyPerk"));

    const auto fields = decode_perk(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EmptyPerk"));
    CHECK(fields.fullName.empty());
    CHECK(fields.description.empty());
    CHECK(fields.icon.empty());
    CHECK_EQ(fields.data.trait, false);
    CHECK_EQ(fields.data.level, 0u);
    CHECK_EQ(fields.data.rankCount, 0u);
    CHECK_EQ(fields.data.playable, false);
    CHECK_EQ(fields.data.hidden, false);
    CHECK(fields.conditions.empty());
    CHECK(fields.entries.empty());
}

TEST_CASE(decode_perk_rejects_short_or_malformed_blocks)
{
    // DATA: only 3, 4 and 5 bytes are accepted.
    std::vector<std::uint8_t> shortData;
    put_tag(shortData, "DATA", {1, 2});
    CHECK(!decode_perk(shortData.data(), shortData.size()).error.empty());

    std::vector<std::uint8_t> longData;
    put_tag(longData, "DATA", std::vector<std::uint8_t>(6, 0));
    CHECK(!decode_perk(longData.data(), longData.size()).error.empty());

    // PRKE must be exactly three bytes and a known type.
    std::vector<std::uint8_t> shortPrke;
    put_tag(shortPrke, "PRKE", {2, 0});
    CHECK(!decode_perk(shortPrke.data(), shortPrke.size()).error.empty());

    std::vector<std::uint8_t> unknownType;
    put_tag(unknownType, "PRKE", {3, 0, 0});
    CHECK(!decode_perk(unknownType.data(), unknownType.size()).error.empty());

    // The DATA size is selected by the PRKE type byte.
    std::vector<std::uint8_t> shortEntryPoint;
    put_tag(shortEntryPoint, "PRKE", {2, 0, 0});
    put_tag(shortEntryPoint, "DATA", {1, 2});
    put_tag(shortEntryPoint, "PRKF", {});
    CHECK(!decode_perk(shortEntryPoint.data(), shortEntryPoint.size()).error.empty());

    std::vector<std::uint8_t> shortQuest;
    put_tag(shortQuest, "PRKE", {0, 0, 0});
    put_tag(shortQuest, "DATA", std::vector<std::uint8_t>(7, 0));
    put_tag(shortQuest, "PRKF", {});
    CHECK(!decode_perk(shortQuest.data(), shortQuest.size()).error.empty());

    std::vector<std::uint8_t> shortAbility;
    put_tag(shortAbility, "PRKE", {1, 0, 0});
    put_tag(shortAbility, "DATA", {1, 2, 3});
    put_tag(shortAbility, "PRKF", {});
    CHECK(!decode_perk(shortAbility.data(), shortAbility.size()).error.empty());

    // Fixed-size condition and function chunks.
    std::vector<std::uint8_t> shortCtda;
    put_tag(shortCtda, "CTDA", std::vector<std::uint8_t>(27, 0));
    CHECK(!decode_perk(shortCtda.data(), shortCtda.size()).error.empty());

    std::vector<std::uint8_t> emptyPrkc;
    put_tag(emptyPrkc, "PRKE", {2, 0, 0});
    put_tag(emptyPrkc, "DATA", {0, 0, 0});
    put_tag(emptyPrkc, "PRKC", {});
    put_tag(emptyPrkc, "PRKF", {});
    CHECK(!decode_perk(emptyPrkc.data(), emptyPrkc.size()).error.empty());

    std::vector<std::uint8_t> emptyEpft;
    put_tag(emptyEpft, "PRKE", {2, 0, 0});
    put_tag(emptyEpft, "DATA", {0, 0, 0});
    put_tag(emptyEpft, "EPFT", {});
    put_tag(emptyEpft, "PRKF", {});
    CHECK(!decode_perk(emptyEpft.data(), emptyEpft.size()).error.empty());

    // The entry frame must be closed.
    std::vector<std::uint8_t> unclosed;
    put_tag(unclosed, "PRKE", {2, 0, 0});
    put_tag(unclosed, "DATA", {0, 0, 0});
    CHECK(!decode_perk(unclosed.data(), unclosed.size()).error.empty());
}

TEST_CASE(perk_constructs_through_the_factory)
{
    register_perk_form();

    const BGSPerk defaulted;
    CHECK_EQ(defaulted.form_type(), 86u);
    CHECK_EQ(defaulted.data().rankCount, 0u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryPerk"));
    put_tag(payload, "FULL", text("Factory Perk"));
    put_tag(payload, "DESC", text("Factory description."));
    put_tag(payload, "ICON", text("interface\\icons\\factory.dds"));
    put_tag(payload, "DATA", {1, 12, 2, 1, 0});
    put_tag(payload, "CTDA", condition_blob(0x40));
    put_tag(payload, "PRKE", {2, 1, 0});
    put_tag(payload, "DATA", {7, 2, 1});
    put_tag(payload, "CTDA", condition_blob(0x50));
    put_tag(payload, "EPFT", {2});
    put_tag(payload, "PRKF", {});

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(BGSPerk::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 86u);

    auto* perk = static_cast<BGSPerk*>(form);
    CHECK_EQ(perk->editor_id(), std::string("FactoryPerk"));
    CHECK_EQ(perk->full_name(), std::string("Factory Perk"));
    CHECK_EQ(perk->description(), std::string("Factory description."));
    CHECK_EQ(perk->icon(), std::string("interface\\icons\\factory.dds"));
    CHECK_EQ(perk->is_trait(), true);
    CHECK_EQ(perk->level(), 12u);
    CHECK_EQ(perk->rank_count(), 2u);
    CHECK_EQ(perk->is_playable(), true);
    CHECK_EQ(perk->is_hidden(), false);

    CHECK_EQ(perk->conditions().size(), static_cast<std::size_t>(1));
    CHECK(same_blob(perk->conditions()[0], condition_blob(0x40)));

    CHECK_EQ(perk->entries().size(), static_cast<std::size_t>(1));
    CHECK_EQ(perk->entries()[0].type, 2u);
    CHECK_EQ(perk->entries()[0].rank, 1u);
    CHECK_EQ(perk->entries()[0].entryPoint, 7u);
    CHECK_EQ(perk->entries()[0].function, 2u);
    CHECK_EQ(perk->entries()[0].conditionCount, 1u);
    CHECK_EQ(perk->entries()[0].conditions.size(), static_cast<std::size_t>(1));
    CHECK(same_blob(perk->entries()[0].conditions[0], condition_blob(0x50)));
    CHECK_EQ(perk->entries()[0].chunks.size(), static_cast<std::size_t>(1));
    CHECK(same_tag(perk->entries()[0].chunks[0].type, "EPFT"));

    form->~FormBase();
}
