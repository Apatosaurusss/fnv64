#include "form_type.hpp"
#include "save_form_type.hpp"
#include "test_support.hpp"

// Expected values come from reading DAT_011A2428 out of the retail image (tests/probe), and are cross-checked against
// the record-type table's names so a wrong index is caught by meaning as well as by number.
TEST_CASE(save_form_type_maps_the_compact_index)
{
    CHECK_EQ(save_form_type::kCount, 55u);
    CHECK_EQ(save_form_type::to_enum(0), 58);    // REFR
    CHECK_EQ(save_form_type::to_enum(7), 57);    // CELL
    CHECK_EQ(save_form_type::to_enum(10), 42);   // NPC_
    CHECK_EQ(save_form_type::to_enum(11), 43);   // CREA
    CHECK_EQ(save_form_type::to_enum(12), 21);   // ACTI
    CHECK_EQ(save_form_type::to_enum(54), 117);  // CDCK
}

TEST_CASE(save_form_type_names_agree_with_the_record_table)
{
    // Index 0 in the save table is a reference; index 7 is a cell. Both are checked through form_type, so the two
    // dumped tables are validated against each other rather than in isolation.
    CHECK_EQ(std::string(form_type::name(save_form_type::to_enum(0))), std::string("REFR"));
    CHECK_EQ(std::string(form_type::name(save_form_type::to_enum(7))), std::string("CELL"));
    CHECK_EQ(std::string(form_type::name(save_form_type::to_enum(10))), std::string("NPC_"));
    CHECK_EQ(std::string(form_type::name(save_form_type::to_enum(54))), std::string("CDCK"));
}

TEST_CASE(save_form_type_round_trips_every_entry)
{
    for (std::uint8_t i = 0; i < save_form_type::kCount; ++i)
    {
        const std::uint8_t formEnum = save_form_type::to_enum(i);
        CHECK(formEnum != 0);
        const auto index = save_form_type::from_enum(formEnum);
        CHECK(index.has_value());
        CHECK_EQ(index.value(), i);
    }
}

TEST_CASE(save_form_type_rejects_types_that_are_not_change_forms)
{
    // TES4 (1), GRUP (2) and GMST (3) never appear in a change-form header.
    CHECK_EQ(save_form_type::from_enum(1).has_value(), false);
    CHECK_EQ(save_form_type::from_enum(2).has_value(), false);
    CHECK_EQ(save_form_type::from_enum(3).has_value(), false);
    // An index past the table reads as NONE, which is what the loader's bounds check produces.
    CHECK_EQ(save_form_type::to_enum(55), 0);
}
