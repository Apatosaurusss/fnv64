#include "form_factory.hpp"
#include "tes_caravan_deck.hpp"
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

std::vector<std::uint8_t> deck_value(std::int32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    return data;
}
} // namespace

TEST_CASE(decode_caravan_deck_reads_the_load_switch)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CaravanDeckVault21"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0x7f)); // dropped: no bounds member
    put_tag(payload, "FULL", text("Vault 21 Deck"));
    put_tag(payload, "DATA", deck_value(55));
    put_tag(payload, "CARD", form_id(0x00123456));
    put_tag(payload, "CARD", form_id(0x00123457));
    put_tag(payload, "CARD", form_id(0x00123458));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{1, 2, 3}); // unknown tags are skipped

    const auto fields = decode_caravan_deck(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("CaravanDeckVault21"));
    CHECK_EQ(fields.fullName, std::string("Vault 21 Deck"));
    CHECK_EQ(fields.data.value, 55);

    // CARD keeps record order; the reference AddHead's, so its own list traverses in reverse.
    CHECK_EQ(fields.cards.size(), std::size_t{3});
    CHECK_EQ(fields.cards[0], 0x00123456u);
    CHECK_EQ(fields.cards[1], 0x00123457u);
    CHECK_EQ(fields.cards[2], 0x00123458u);
}

TEST_CASE(decode_caravan_deck_keeps_the_reset_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_caravan_deck(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Defaults"));
    CHECK(fields.fullName.empty());
    // TESCaravanDeck::ResetFormData zeroes data.m_iValue and allocates an empty card list.
    CHECK_EQ(fields.data.value, 0);
    CHECK(fields.cards.empty());
}

TEST_CASE(decode_caravan_deck_zero_fills_short_blocks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "FULL", std::vector<std::uint8_t>{}); // zero-length FULL clears the name
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x11, 0x22, 0x33});
    put_tag(payload, "CARD", std::vector<std::uint8_t>{0xaa, 0xbb});
    put_tag(payload, "CARD", std::vector<std::uint8_t>{});

    const auto fields = decode_caravan_deck(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.fullName.empty());
    // ReadTypedData copies min(chunk, 4) into the zeroed member, so the missing top byte stays zero.
    CHECK_EQ(fields.data.value, 0x00332211);
    CHECK_EQ(fields.cards.size(), std::size_t{2});
    CHECK_EQ(fields.cards[0], 0x0000bbaau);
    CHECK_EQ(fields.cards[1], 0u);

    // An empty DATA leaves the member at its reset value of 0.
    std::vector<std::uint8_t> emptyData;
    put_tag(emptyData, "DATA", std::vector<std::uint8_t>{});
    const auto emptyFields = decode_caravan_deck(emptyData.data(), emptyData.size());
    CHECK(emptyFields.error.empty());
    CHECK_EQ(emptyFields.data.value, 0);
}

TEST_CASE(decode_caravan_deck_reads_a_signed_value)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", deck_value(-7));

    const auto fields = decode_caravan_deck(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.value, -7);
}

TEST_CASE(decode_caravan_deck_caps_the_editor_id_at_512_bytes)
{
    // GetChunkData(editorID, 512) copies 511 bytes and forces a terminator when the chunk is larger.
    std::vector<std::uint8_t> longId(600, 'A');

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", longId);

    const auto fields = decode_caravan_deck(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId.size(), TESCaravanDeck::kEditorIdBytes - 1);
    CHECK(fields.editorId == std::string(511, 'A'));
}

TEST_CASE(decode_caravan_deck_rejects_broken_framing)
{
    {
        // A subrecord header that stops after the tag cannot be framed.
        std::vector<std::uint8_t> payload{'E', 'D', 'I', 'D', 0x01};
        CHECK(!decode_caravan_deck(payload.data(), payload.size()).error.empty());
    }
    {
        // A declared size that runs past the payload cannot be framed.
        std::vector<std::uint8_t> payload{'C', 'A', 'R', 'D', 0x40, 0x00, 'A'};
        CHECK(!decode_caravan_deck(payload.data(), payload.size()).error.empty());
    }
    {
        // An extended size with no following subrecord cannot be framed.
        std::vector<std::uint8_t> payload{'X', 'X', 'X', 'X', 0x04, 0x00, 0x04, 0x00, 0x00, 0x00};
        CHECK(!decode_caravan_deck(payload.data(), payload.size()).error.empty());
    }
}

TEST_CASE(caravan_deck_constructs_through_the_factory)
{
    register_caravan_deck_form();

    const TESCaravanDeck defaulted;
    CHECK_EQ(defaulted.form_type(), 117u);
    CHECK_EQ(defaulted.value(), 0);
    CHECK(defaulted.cards().empty());

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryDeck"));
    put_tag(payload, "FULL", text("Factory Deck"));
    put_tag(payload, "DATA", deck_value(12));
    put_tag(payload, "CARD", form_id(0x00030405));
    put_tag(payload, "CARD", form_id(0x00060708));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(117, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 117u);
    CHECK_EQ(port_form_size(117), sizeof(TESCaravanDeck));

    auto* deck = static_cast<TESCaravanDeck*>(form);
    CHECK_EQ(deck->editor_id(), std::string("FactoryDeck"));
    CHECK_EQ(deck->full_name(), std::string("Factory Deck"));
    CHECK_EQ(deck->data().value, 12);
    CHECK_EQ(deck->value(), 12);
    CHECK_EQ(deck->cards().size(), std::size_t{2});
    CHECK_EQ(deck->cards()[0], 0x00030405u);
    CHECK_EQ(deck->cards()[1], 0x00060708u);
    form->~FormBase();
}
