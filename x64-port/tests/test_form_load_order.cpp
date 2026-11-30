#include "form_load_order.hpp"
#include "test_support.hpp"

TEST_CASE(resolve_record_id_maps_masters_self_and_reserved_ids)
{
    // A plugin in slot 3 whose masters are slots 0 and 1, as FalloutNV.esm + a DLC would be.
    const std::vector<std::size_t> masters{0, 1};

    CHECK_EQ(resolve_record_id(3, masters, 0x00001000), 0x00001000u);   // master 0 -> slot 0
    CHECK_EQ(resolve_record_id(3, masters, 0x01001000), 0x01001000u);   // master 1 -> slot 1
    CHECK_EQ(resolve_record_id(3, masters, 0x02001000), 0x03001000u);   // high byte == master count: the plugin
    CHECK_EQ(resolve_record_id(3, masters, 0x05001000), 0x03001000u);   // past the list: the plugin
    CHECK_EQ(resolve_record_id(3, masters, 0x020007ff), 0x000007ffu);   // reserved 1..0x7ff: first file
    CHECK_EQ(resolve_record_id(3, masters, 0x010007ff), 0x000007ffu);

    // Local id 0 is not reserved, and a high byte naming a master still applies.
    CHECK_EQ(resolve_record_id(3, masters, 0x02000000), 0x03000000u);
    CHECK_EQ(resolve_record_id(3, masters, 0x01000000), 0x01000000u);
}

TEST_CASE(first_file_looks_up_only_reserved_ids)
{
    // ConstructObject's guard: abNoExistingForms is true only for the first compiled file, so slot 0 consults the live
    // table only for the reserved 1..0x7ff range. Every later file always looks up and can override.
    CHECK(looks_up_existing_form(0, 0x00000012u));
    CHECK(looks_up_existing_form(0, 0x000007ffu));
    CHECK_EQ(looks_up_existing_form(0, 0x00000800u), false);
    CHECK_EQ(looks_up_existing_form(0, 0x00001234u), false);
    CHECK_EQ(looks_up_existing_form(0, 0u), false);       // local id 0 is not reserved
    CHECK(looks_up_existing_form(1, 0x01001234u));
    CHECK(looks_up_existing_form(1, 0x00001234u));
}

TEST_CASE(resolve_record_id_with_no_masters_uses_the_plugin_slot)
{
    const std::vector<std::size_t> none;
    CHECK_EQ(resolve_record_id(0, none, 0x00001234), 0x00001234u);
    CHECK_EQ(resolve_record_id(2, none, 0x05001234), 0x02001234u);
}
