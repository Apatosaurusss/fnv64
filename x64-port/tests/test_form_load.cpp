#include "form_load.hpp"
#include "test_support.hpp"

TEST_CASE(loaded_form_flags_derive_the_master_bit_from_the_file)
{
    // A new form from an ESM: record flags are copied, the master bit is set from the file, active marks it altered.
    CHECK_EQ(loaded_form_flags(0, false, true, true), 0x1u | 0x2u);
    // A new form from an ESP: the master bit is cleared even if the record carried it.
    CHECK_EQ(loaded_form_flags(kFormMasterFlag, false, false, true), 0x0u | 0x2u);
    // Not active: no altered bit.
    CHECK_EQ(loaded_form_flags(0, false, true, false), 0x1u);
}

TEST_CASE(loaded_form_flags_keep_the_owner_master_on_an_override)
{
    // TESDataHandler::LoadForm snapshots the live form's master bit before the load; an override never loses it.
    CHECK_EQ(loaded_form_flags(0, true, false, true), 0x1u | 0x2u);
    CHECK_EQ(loaded_form_flags(kFormMasterFlag, true, true, true), 0x1u | 0x2u);
}

TEST_CASE(loaded_form_flags_preserve_temporary_and_deleted)
{
    // TESFile::LoadForm copies the record word verbatim; only the master and altered bits are re-derived.
    CHECK_EQ(loaded_form_flags(kFormTemporaryFlag | kFormCompressedFlag, false, true, true),
             kFormTemporaryFlag | kFormCompressedFlag | kFormMasterFlag | kFormAlteredFlag);
    CHECK_EQ(loaded_form_flags(kFormDeletedFlag, false, false, false), kFormDeletedFlag);
}
