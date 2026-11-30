#include "form_flags.hpp"
#include "test_support.hpp"

TEST_CASE(form_flags_bits_match_the_reference)
{
    using form_flags::Flag;
    CHECK_EQ(form_flags::bit(Flag::Master), 0x1u);
    CHECK_EQ(form_flags::bit(Flag::Altered), 0x2u);
    CHECK_EQ(form_flags::bit(Flag::Initialized), 0x8u);
    CHECK_EQ(form_flags::bit(Flag::Deleted), 0x20u);
    CHECK_EQ(form_flags::bit(Flag::HasSpoken), 0x40u);
    CHECK_EQ(form_flags::bit(Flag::Disabled), 0x800u);
    CHECK_EQ(form_flags::bit(Flag::Changed), 0x4000u);
    CHECK_EQ(form_flags::bit(Flag::HavokDeath), 0x10000u);
    CHECK_EQ(form_flags::bit(Flag::NeedsProcessChange), 0x20000u);
    CHECK_EQ(form_flags::bit(Flag::IgnoreFriendlyHits), 0x100000u);
    CHECK_EQ(form_flags::bit(Flag::StillLoading), 0x200000u);
    CHECK_EQ(form_flags::bit(Flag::Destroyed), 0x800000u);
    CHECK_EQ(form_flags::bit(Flag::Destructible), 0x1000000u);
}

TEST_CASE(form_flags_set_and_clear)
{
    using form_flags::Flag;
    std::uint32_t flags = form_flags::bit(Flag::Initialized);
    CHECK_EQ(form_flags::has(flags, Flag::Initialized), true);
    CHECK_EQ(form_flags::has(flags, Flag::Altered), false);

    flags = form_flags::with(flags, Flag::Altered);
    CHECK_EQ(flags, 0xau);
    flags = form_flags::without(flags, Flag::Initialized);
    CHECK_EQ(flags, 0x2u);
    // Clearing a bit that is not set changes nothing.
    CHECK_EQ(form_flags::without(flags, Flag::Deleted), 0x2u);
}

TEST_CASE(form_flags_save_masks_keep_their_subsets)
{
    // The reference keeps 0x00912860 for references and 0x40000c20 for everything else.
    CHECK_EQ(form_flags::kReferenceSaveMask, 0x00912860u);
    CHECK_EQ(form_flags::kOtherSaveMask, 0x40000c20u);

    const std::uint32_t everything = 0xffffffffu;
    CHECK_EQ(form_flags::saved_flags(everything, true), 0x00912860u);
    CHECK_EQ(form_flags::saved_flags(everything, false), 0x40000c20u);

    // "Deleted" and "disabled" survive for both kinds; "has spoken" only for references.
    CHECK_EQ(form_flags::saved_flags(0x20u, false), 0x20u);
    CHECK_EQ(form_flags::saved_flags(0x800u, false), 0x800u);
    // "Changed" (0x4000) is NOT in the save mask, so it is not written to the file.
    CHECK_EQ(form_flags::saved_flags(0x4000u, false), 0u);
    CHECK_EQ(form_flags::saved_flags(0x20u, false), 0x20u);
    CHECK_EQ(form_flags::saved_flags(0x40u, true), 0x40u);
    CHECK_EQ(form_flags::saved_flags(0x40u, false), 0u);
}
