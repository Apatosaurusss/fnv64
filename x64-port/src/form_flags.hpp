#pragma once

#include <cstdint>

// The 32-bit iFormFlags word at TESForm+0x8. Bit meanings are from the reconstructed accessors (src/fallout_shared/
// tesform.cpp) and the save/load masks from the loader (tesform.cpp:252-254).
namespace form_flags
{
enum class Flag : std::uint32_t
{
    Master = 0x00000001,             // in a master file
    Altered = 0x00000002,            // changed since load
    Initialized = 0x00000008,        // set by the constructor
    Deleted = 0x00000020,
    HasSpoken = 0x00000040,
    Disabled = 0x00000800,
    Changed = 0x00004000,            // save/load notification
    HavokDeath = 0x00010000,
    NeedsProcessChange = 0x00020000,
    IgnoreFriendlyHits = 0x00100000,
    StillLoading = 0x00200000,
    Destroyed = 0x00800000,
    Destructible = 0x01000000,
};

constexpr std::uint32_t bit(Flag flag) noexcept
{
    return static_cast<std::uint32_t>(flag);
}

constexpr bool has(std::uint32_t flags, Flag flag) noexcept
{
    return (flags & bit(flag)) != 0;
}

constexpr std::uint32_t with(std::uint32_t flags, Flag flag) noexcept
{
    return flags | bit(flag);
}

constexpr std::uint32_t without(std::uint32_t flags, Flag flag) noexcept
{
    return flags & ~bit(flag);
}

// What a change form keeps in the save: references keep one subset, everything else another.
constexpr std::uint32_t kReferenceSaveMask = 0x00912860u;
constexpr std::uint32_t kOtherSaveMask = 0x40000c20u;

constexpr std::uint32_t saved_flags(std::uint32_t flags, bool is_reference) noexcept
{
    return flags & (is_reference ? kReferenceSaveMask : kOtherSaveMask);
}
} // namespace form_flags
