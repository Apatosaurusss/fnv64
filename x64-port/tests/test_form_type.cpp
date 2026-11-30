#include "form_type.hpp"
#include "test_support.hpp"

#include <cstring>

TEST_CASE(form_type_table_has_the_engine_order)
{
    CHECK_EQ(form_type::kCount, 121u);

    // The indices the engine relies on: the file header, the group, game settings, and the common record types.
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("TES4")), 1);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("GRUP")), 2);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("GMST")), 3);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("GLOB")), 6);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("NPC_")), 42);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("CELL")), 57);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("REFR")), 58);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("WRLD")), 65);
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("SLPD")), 120);
}

TEST_CASE(form_type_names_match_the_signatures)
{
    CHECK_EQ(std::string(form_type::name(1)), std::string("TES4"));
    CHECK_EQ(std::string(form_type::name(3)), std::string("GMST"));
    CHECK_EQ(std::string(form_type::name(58)), std::string("REFR"));
    CHECK_EQ(std::string(form_type::name(121)), std::string("?"));
}

TEST_CASE(form_type_round_trips_every_entry)
{
    for (std::uint8_t i = 0; i < form_type::kCount; ++i)
    {
        const std::uint32_t fourcc = form_type::signature(i);
        CHECK(fourcc != 0);
        // Every entry's signature must map back to its own index; the table has no duplicates.
        CHECK_EQ(form_type::from_signature(fourcc), i);
        // And the name is the same four characters, in order.
        const char* text = form_type::name(i);
        CHECK_EQ(std::strlen(text), 4u);
        char text4[5] = {text[0], text[1], text[2], text[3], 0};
        CHECK_EQ(form_type::pack_signature(text4), fourcc);
    }
}

TEST_CASE(form_type_returns_none_for_an_unknown_signature)
{
    // FindFormEnumIndex returns 0 (NONE) when the signature is absent, so an unknown type is indistinguishable from
    // index 0 by design.
    CHECK_EQ(form_type::from_signature(form_type::pack_signature("ZZZZ")), 0);
    CHECK_EQ(form_type::from_signature(0), 0);
}
