#include "form_factory.hpp"
#include "tes_object_term.hpp"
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

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}
} // namespace

TEST_CASE(decode_term_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultTerminal"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "FULL", text("Vault 101 Terminal"));
    put_tag(payload, "MODL", text("terminals\\terminal01.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "DESC", text("Welcome to RobCo Industries (TM) Termlink"));
    put_tag(payload, "SNAM", form_id(0x00012346));
    put_tag(payload, "PNAM", form_id(0x00012347));
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{2, 0x03, 4, 0});

    put_tag(payload, "ITXT", text("Open Door"));
    put_tag(payload, "RNAM", text("Door opened."));
    put_tag(payload, "ANAM", std::vector<std::uint8_t>{0x03});
    put_tag(payload, "INAM", form_id(0x00012348));
    put_tag(payload, "TNAM", form_id(0x00012349));

    put_tag(payload, "ITXT", text("Log Entry"));
    put_tag(payload, "RNAM", text("Reading log."));

    const auto fields = decode_term(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("VaultTerminal"));
    CHECK_EQ(fields.model, std::string("terminals\\terminal01.nif"));
    CHECK_EQ(fields.fullName, std::string("Vault 101 Terminal"));
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.header, std::string("Welcome to RobCo Industries (TM) Termlink"));
    CHECK_EQ(fields.loopingSound, 0x00012346u);
    CHECK_EQ(fields.passwordNote, 0x00012347u);
    CHECK_EQ(fields.difficulty, 2u);
    CHECK_EQ(fields.flags, 3u);
    CHECK_EQ(fields.serverType, 4u);
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[2], 30);

    CHECK_EQ(fields.menuItems.size(), std::size_t{2});
    CHECK_EQ(fields.menuItems[0].itemText, std::string("Open Door"));
    CHECK_EQ(fields.menuItems[0].resultText, std::string("Door opened."));
    CHECK_EQ(fields.menuItems[0].flags, 3u);
    CHECK_EQ(fields.menuItems[0].displayNote, 0x00012348u);
    CHECK_EQ(fields.menuItems[0].subMenu, 0x00012349u);
    CHECK_EQ(fields.menuItems[1].itemText, std::string("Log Entry"));
    CHECK_EQ(fields.menuItems[1].resultText, std::string("Reading log."));
    CHECK_EQ(fields.menuItems[1].flags, 0u);
}

TEST_CASE(decode_term_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_term(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(fields.header.empty());
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.loopingSound, 0u);
    CHECK_EQ(fields.passwordNote, 0u);
    CHECK_EQ(fields.difficulty, 0u);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.serverType, 0u);
    CHECK(fields.menuItems.empty());
    CHECK_EQ(fields.bounds.present, false);
}

TEST_CASE(decode_term_zero_fills_a_short_dnam)
{
    // GetChunkData zero-fills the four-byte DNAM destination, so a two-byte chunk keeps difficulty and flags and
    // leaves the server type zero.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{1, 2});

    const auto fields = decode_term(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.difficulty, 1u);
    CHECK_EQ(fields.flags, 2u);
    CHECK_EQ(fields.serverType, 0u);
}

TEST_CASE(decode_term_rejects_a_short_form_id_and_obnd)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SNAM", std::vector<std::uint8_t>{1, 2});

    auto fields = decode_term(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("SNAM") != std::string::npos);

    payload.clear();
    put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));
    fields = decode_term(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);
}

TEST_CASE(decode_term_ignores_wnam_and_other_unknown_tags)
{
    // A TERM has no WNAM (that is TESObjectACTI's Water Type); the header comes from DESC only.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "WNAM", text("Not a TERM header"));
    put_tag(payload, "DESC", text("Real header"));
    put_tag(payload, "MODL", text("terminals\\keep.nif"));
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0, 0, 0, 0});   // texture-swap count 0, not a path

    const auto fields = decode_term(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.header, std::string("Real header"));
    CHECK_EQ(fields.model, std::string("terminals\\keep.nif"));
}

TEST_CASE(term_constructs_through_the_factory)
{
    register_term_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultTerminal"));
    put_tag(payload, "FULL", text("Vault 101 Terminal"));
    put_tag(payload, "MODL", text("terminals\\terminal01.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "DESC", text("Termlink"));
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{1, 0x02, 0, 0});
    put_tag(payload, "ITXT", text("Open Door"));
    put_tag(payload, "RNAM", text("Door opened."));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(23, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 23u);

    auto* term = static_cast<TESObjectTERM*>(form);
    CHECK_EQ(term->model(), std::string("terminals\\terminal01.nif"));
    CHECK_EQ(term->full_name(), std::string("Vault 101 Terminal"));
    CHECK_EQ(term->script(), 0x00012345u);
    CHECK_EQ(term->header(), std::string("Termlink"));
    CHECK_EQ(term->difficulty(), 1u);
    CHECK(term->is_unlocked());
    CHECK(!term->is_leveled());
    CHECK_EQ(term->menu_items().size(), std::size_t{1});
    CHECK_EQ(term->menu_items()[0].itemText, std::string("Open Door"));
    form->~FormBase();
}

TEST_CASE(term_factory_refuses_a_malformed_record)
{
    register_term_form();

    // A declared chunk whose payload is missing is a malformed subrecord walk, not a default.
    const std::uint8_t truncated[] = {'D', 'N', 'A', 'M', 0x04, 0x00, 0x01};
    const char* error = nullptr;
    alignas(FormBase) unsigned char memory[1024] = {};
    CHECK(construct_form(23, memory, truncated, sizeof truncated, &error) == nullptr);
    CHECK(!std::string(error).empty());
}
