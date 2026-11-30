#include "form_factory.hpp"
#include "tes_combat_style.hpp"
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
    for (int index = 0; index < 4; ++index)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * index)) & 0xff));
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

// `count` little-endian words, `seed`, `seed + 1`, ... so every position is distinct.
std::vector<std::uint8_t> words(std::size_t count, std::uint32_t seed)
{
    std::vector<std::uint8_t> data;
    for (std::size_t index = 0; index < count; ++index)
        put_u32(data, seed + static_cast<std::uint32_t>(index));
    return data;
}

float word_as_float(std::uint32_t word)
{
    float value = 0.0f;
    std::memcpy(&value, &word, sizeof(value));
    return value;
}
} // namespace

TEST_CASE(decode_combat_style_reads_one_chunk_from_each_group)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TestStyle"));
    put_tag(payload, "CSTD", words(CombatStyleData::kCount, 0x1000));
    put_tag(payload, "CSAD", words(AdvancedCombatStyleData::kCount, 0x2000));
    put_tag(payload, "CSSD", words(SimpleCombatStyleData::kCount, 0x3000));

    const auto fields = decode_combat_style(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("TestStyle"));
    CHECK_EQ(fields.stats.data[0], 0x1000u);
    CHECK_EQ(fields.stats.data[CombatStyleData::kCount - 1], 0x1016u);
    CHECK_EQ(fields.advanced.data[0], 0x2000u);
    CHECK_EQ(fields.advanced.data[AdvancedCombatStyleData::kCount - 1], 0x2014u);
    CHECK_EQ(fields.simple.data[0], 0x3000u);
    CHECK_EQ(fields.simple.data[SimpleCombatStyleData::kCount - 1], 0x300fu);
}

TEST_CASE(decode_combat_style_keeps_zero_defaults)
{
    const auto empty = decode_combat_style(nullptr, 0);
    CHECK(empty.error.empty());
    CHECK(empty.editorId.empty());
    for (const auto word : empty.stats.data)
        CHECK_EQ(word, 0u);
    for (const auto word : empty.advanced.data)
        CHECK_EQ(word, 0u);
    for (const auto word : empty.simple.data)
        CHECK_EQ(word, 0u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyName"));
    const auto named = decode_combat_style(payload.data(), payload.size());
    CHECK(named.error.empty());
    CHECK_EQ(named.editorId, std::string("OnlyName"));
    CHECK_EQ(named.stats.data[0], 0u);
}

TEST_CASE(decode_combat_style_rejects_short_fixed_chunks)
{
    std::vector<std::uint8_t> cstd;
    put_tag(cstd, "CSTD", words(CombatStyleData::kCount - 1, 1));
    CHECK(!decode_combat_style(cstd.data(), cstd.size()).error.empty());

    std::vector<std::uint8_t> csad;
    put_tag(csad, "CSAD", words(AdvancedCombatStyleData::kCount - 1, 1));
    CHECK(!decode_combat_style(csad.data(), csad.size()).error.empty());

    std::vector<std::uint8_t> cssd;
    put_tag(cssd, "CSSD", words(SimpleCombatStyleData::kCount - 1, 1));
    CHECK(!decode_combat_style(cssd.data(), cssd.size()).error.empty());

    std::vector<std::uint8_t> obnd;
    put_tag(obnd, "OBND", std::vector<std::uint8_t>(11, 0));
    CHECK(!decode_combat_style(obnd.data(), obnd.size()).error.empty());
}

TEST_CASE(decode_combat_style_skips_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{1, 2, 3, 4, 5});
    put_tag(payload, "CSTF", std::vector<std::uint8_t>(16, 0x5a)); // a Fallout 4 tag this loader does not read
    put_tag(payload, "CSTD", words(CombatStyleData::kCount, 7));

    const auto fields = decode_combat_style(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.stats.data[0], 7u);
    CHECK_EQ(fields.stats.data[1], 8u);
}

TEST_CASE(decode_combat_style_applies_legacy_cssd_fixup_before_form_version_12)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CSSD", std::vector<std::uint8_t>(SimpleCombatStyleData::kWireSize, 0));

    const auto current = decode_combat_style(payload.data(), payload.size(), kCombatStyleFormVersion);
    CHECK(current.error.empty());
    CHECK_EQ(word_as_float(current.simple.data[8]), 0.0f);
    CHECK_EQ(word_as_float(current.simple.data[11]), 0.0f);

    const auto legacy = decode_combat_style(payload.data(), payload.size(), 11);
    CHECK(legacy.error.empty());
    CHECK_EQ(word_as_float(legacy.simple.data[8]), 1.0f);
    CHECK_EQ(word_as_float(legacy.simple.data[11]), 1.0f);
    CHECK_EQ(word_as_float(legacy.simple.data[7]), 0.0f);
    CHECK_EQ(word_as_float(legacy.simple.data[12]), 0.0f);
}

TEST_CASE(combat_style_factory_registers_csty_type_74)
{
    register_combat_style_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryStyle"));
    put_tag(payload, "CSAD", words(AdvancedCombatStyleData::kCount, 0x40));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    auto* form = construct_form(TESCombatStyle::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 74u);
    CHECK_EQ(static_cast<TESCombatStyle*>(form)->editor_id(), std::string("FactoryStyle"));
    CHECK_EQ(static_cast<TESCombatStyle*>(form)->advanced().data[0], 0x40u);
    CHECK_EQ(port_form_size(TESCombatStyle::kFormType), sizeof(TESCombatStyle));
    form->~FormBase();

    std::vector<std::uint8_t> broken;
    put_tag(broken, "CSTD", std::vector<std::uint8_t>(8, 0));
    alignas(FormBase) unsigned char brokenMemory[1024] = {};
    const char* brokenError = nullptr;
    CHECK(construct_form(TESCombatStyle::kFormType, brokenMemory, broken.data(), broken.size(), &brokenError) ==
          nullptr);
    CHECK(brokenError != nullptr);
}
