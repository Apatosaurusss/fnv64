#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

// The 6-bit form-type field in a save's change-form header is not ENUM_FORM_ID: it is a compact index into this
// 55-entry table at DAT_011A2428, which the loader maps through GetFormType (0x00853640) before use.
//
// Provenance: dumped from the retail image through tests/probe; the values are the ENUM_FORM_ID numbers that
// form_type.hpp names (e.g. 58 = REFR, 57 = CELL), and the count matches DAT_011DE3E0 = 55.
namespace save_form_type
{
constexpr std::size_t kCount = 55;

constexpr std::uint8_t kIndexToEnum[kCount] = {
    58, 59, 60, 61, 62, 63, 64, 57, 70, 71, 42, 43, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
    34, 39, 40, 41, 46, 47, 48, 49, 97, 7,  8,  73, 67, 85, 44, 45, 52, 78, 103, 104, 105, 106, 107,
    108, 109, 110, 113, 114, 115, 116, 117,
};

constexpr std::uint8_t to_enum(std::uint8_t index) noexcept
{
    return index < kCount ? kIndexToEnum[index] : 0;
}

// The inverse map the saver needs: ENUM_FORM_ID -> the compact index written into the header. Returns nothing when the
// type has no compact slot - TES4, GRUP and GMST are not change forms and are absent from the table.
constexpr std::optional<std::uint8_t> from_enum(std::uint8_t formEnum) noexcept
{
    for (std::uint8_t i = 0; i < kCount; ++i)
        if (kIndexToEnum[i] == formEnum)
            return i;
    return std::nullopt;
}
} // namespace save_form_type
