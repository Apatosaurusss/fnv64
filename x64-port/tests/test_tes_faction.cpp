#include "form_factory.hpp"
#include "form_type.hpp"
#include "tes_faction.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

static_assert(form_type::from_signature(form_type::pack_signature("FACT")) == 8,
              "FACT is form type 8 in the engine's record table");
static_assert(TESFaction::kFormType == 8);
static_assert(kFactionRelationBytes == 12);
static_assert(kFactionBoundDataBytes == 12);
static_assert(kFactionConditionBytes == 28);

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

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

std::vector<std::uint8_t> reaction(std::uint32_t target, std::int32_t value, std::int32_t fight)
{
    std::vector<std::uint8_t> out;
    put_u32(out, target);
    put_u32(out, static_cast<std::uint32_t>(value));
    put_u32(out, static_cast<std::uint32_t>(fight));
    return out;
}

std::vector<std::uint8_t> condition(std::uint8_t marker)
{
    std::vector<std::uint8_t> out(kFactionConditionBytes, 0);
    out[0] = marker;
    out[1] = 0xa5;
    out[27] = 0x5a;
    return out;
}
} // namespace

TEST_CASE(decode_faction_reads_identity_flags_reactions_and_a_rank)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TestFaction"));
    put_tag(payload, "OBND", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12});
    put_tag(payload, "FULL", text("Test Faction"));
    put_tag(payload, "XNAM", reaction(0x00000007, 3, 1));
    put_tag(payload, "XNAM", reaction(0x00000009, -1, 2));
    put_tag(payload, "DATA", {0x05, 0x02, 0xff, 0xee});
    put_tag(payload, "RNAM", {0, 0, 0, 0});
    put_tag(payload, "MNAM", text("Private"));
    put_tag(payload, "FNAM", text("Private"));
    put_tag(payload, "INAM", text("textures\\insignia.dds"));
    put_tag(payload, "CTDA", condition(0x11));
    put_tag(payload, "WMI1", {0x45, 0x23, 0x01, 0x00});
    put_tag(payload, "CNAM", {0, 0, 0, 0}); // Not in the retail switch; skipped.

    const auto fields = decode_faction(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("TestFaction"));
    CHECK_EQ(fields.fullName, std::string("Test Faction"));
    CHECK(fields.hasBoundData);
    CHECK_EQ(fields.boundData[0], 1u);
    CHECK_EQ(fields.boundData[11], 12u);
    CHECK_EQ(fields.flags, 0xeeff0205u);
    CHECK_EQ(fields.reactions.size(), 2u);
    CHECK_EQ(fields.reactions[0].target, 0x00000007u);
    CHECK_EQ(fields.reactions[0].reaction, 3);
    CHECK_EQ(fields.reactions[0].fightReaction, 1);
    CHECK_EQ(fields.reactions[1].target, 0x00000009u);
    CHECK_EQ(fields.reactions[1].reaction, -1);
    CHECK_EQ(fields.reactions[1].fightReaction, 2);
    CHECK_EQ(fields.ranks.size(), 1u);
    CHECK_EQ(fields.ranks[0].number, 0u);
    CHECK_EQ(fields.ranks[0].maleName, std::string("Private"));
    CHECK_EQ(fields.ranks[0].femaleName, std::string("Private"));
    CHECK_EQ(fields.ranks[0].insignia, std::string("textures\\insignia.dds"));
    CHECK_EQ(fields.ranks[0].conditions.size(), 1u);
    CHECK_EQ(fields.ranks[0].conditions[0][0], 0x11u);
    CHECK_EQ(fields.reputation, 0x00012345u);
}

TEST_CASE(decode_faction_preserves_rank_order_and_rank_conditions)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Ordered"));
    put_tag(payload, "CTDA", condition(0x01)); // Before the first RNAM: a record-level condition.
    put_tag(payload, "RNAM", {0, 0, 0, 0});
    put_tag(payload, "MNAM", text("Rank Zero"));
    put_tag(payload, "FNAM", text("Rank Zero F"));
    put_tag(payload, "CTDA", condition(0x10));
    put_tag(payload, "CTDA", condition(0x11));
    put_tag(payload, "INAM", text("zero.dds"));
    put_tag(payload, "RNAM", {1, 0, 0, 0});
    put_tag(payload, "MNAM", text("Rank One"));
    put_tag(payload, "CTDA", condition(0x20));
    put_tag(payload, "RNAM", {2, 0, 0, 0});
    put_tag(payload, "FNAM", text("Rank Two F"));

    const auto fields = decode_faction(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.conditions.size(), 1u);
    CHECK_EQ(fields.conditions[0][0], 0x01u);
    CHECK_EQ(fields.ranks.size(), 3u);
    CHECK_EQ(fields.ranks[0].number, 0u);
    CHECK_EQ(fields.ranks[1].number, 1u);
    CHECK_EQ(fields.ranks[2].number, 2u);
    CHECK_EQ(fields.ranks[0].maleName, std::string("Rank Zero"));
    CHECK_EQ(fields.ranks[1].maleName, std::string("Rank One"));
    CHECK_EQ(fields.ranks[2].maleName, std::string(""));
    CHECK_EQ(fields.ranks[0].femaleName, std::string("Rank Zero F"));
    CHECK_EQ(fields.ranks[2].femaleName, std::string("Rank Two F"));
    CHECK_EQ(fields.ranks[0].conditions.size(), 2u);
    CHECK_EQ(fields.ranks[0].conditions[0][0], 0x10u);
    CHECK_EQ(fields.ranks[0].conditions[1][0], 0x11u);
    CHECK_EQ(fields.ranks[1].conditions.size(), 1u);
    CHECK_EQ(fields.ranks[1].conditions[0][0], 0x20u);
    CHECK_EQ(fields.ranks[2].conditions.size(), 0u);
}

TEST_CASE(decode_faction_zero_fills_short_fixed_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", {1, 2, 3, 4, 5});
    put_tag(payload, "DATA", {0x34, 0x12});
    put_tag(payload, "XNAM", {7, 0, 0, 0, 0x34, 0x12});
    put_tag(payload, "RNAM", {0x05, 0x00});
    put_tag(payload, "WMI1", {1, 2, 3});

    const auto fields = decode_faction(payload.data(), payload.size(), kFactionFormVersion);
    CHECK(fields.error.empty());
    CHECK(fields.hasBoundData);
    CHECK_EQ(fields.boundData[0], 1u);
    CHECK_EQ(fields.boundData[4], 5u);
    CHECK_EQ(fields.boundData[5], 0u);
    CHECK_EQ(fields.boundData[11], 0u);
    CHECK_EQ(fields.flags, 0x00001234u);
    CHECK_EQ(fields.reactions.size(), 1u);
    CHECK_EQ(fields.reactions[0].target, 7u);
    CHECK_EQ(fields.reactions[0].reaction, 0x00001234);
    CHECK_EQ(fields.reactions[0].fightReaction, 0);
    CHECK_EQ(fields.ranks.size(), 1u);
    CHECK_EQ(fields.ranks[0].number, 5u);
    CHECK_EQ(fields.reputation, 0x00030201u);
}

TEST_CASE(decode_faction_sign_extends_legacy_one_byte_flags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", {0x80});

    const auto fields = decode_faction(payload.data(), payload.size(), 8);
    CHECK(fields.error.empty());
    CHECK_EQ(fields.flags, 0xffffff80u);

    const auto current = decode_faction(payload.data(), payload.size(), 15);
    CHECK(current.error.empty());
    CHECK_EQ(current.flags, 0x00000080u); // The four-byte path zero-fills the missing bytes.
}

TEST_CASE(decode_faction_rejects_a_short_condition_blob)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CTDA", std::vector<std::uint8_t>(kFactionConditionBytes - 1, 0));
    CHECK(!decode_faction(payload.data(), payload.size()).error.empty());
}

TEST_CASE(faction_defaults_match_reset_form_data)
{
    TESFaction faction;
    CHECK_EQ(faction.form_type(), 8u);
    CHECK_EQ(faction.form_flags(), 0u);
    CHECK(faction.editor_id().empty());
    CHECK(faction.full_name().empty());
    CHECK(!faction.has_bound_data());
    CHECK_EQ(faction.bound_data()[0], 0u);
    CHECK_EQ(faction.flags(), 0u);
    CHECK(faction.reactions().empty());
    CHECK(faction.ranks().empty());
    CHECK(faction.conditions().empty());
    CHECK_EQ(faction.reputation(), 0u);
}

TEST_CASE(faction_factory_registers_type_8)
{
    register_faction_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryFaction"));
    put_tag(payload, "FULL", text("Factory Faction"));
    put_tag(payload, "DATA", {0x02, 0, 0, 0});
    put_tag(payload, "XNAM", reaction(0x00000042, 1, 3));
    put_tag(payload, "RNAM", {0, 0, 0, 0});
    put_tag(payload, "MNAM", text("Member"));

    alignas(FormBase) unsigned char memory[2048] = {};
    const char* error = nullptr;
    auto* form = construct_form(TESFaction::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 8u);

    const auto* faction = static_cast<const TESFaction*>(form);
    CHECK_EQ(faction->editor_id(), std::string("FactoryFaction"));
    CHECK_EQ(faction->full_name(), std::string("Factory Faction"));
    CHECK_EQ(faction->flags(), 2u);
    CHECK_EQ(faction->reactions().size(), 1u);
    CHECK_EQ(faction->reactions()[0].target, 0x00000042u);
    CHECK_EQ(faction->ranks().size(), 1u);
    CHECK_EQ(faction->ranks()[0].maleName, std::string("Member"));
    form->~FormBase();
}
