#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

// Emitters for the change-form records of the first ported base-object types. A record has the BGSSaveLoadFormHeader
// shape (9 bytes: packed 24-bit FormID table index, little-endian change flags, size-kind/type byte, version) followed
// by a width-prefixed payload length and the payload itself. Every payload field ends with the 0x7C separator, and the
// length counts those separators.
//
// The save-type index is the low six bits of the type byte and indexes save_form_type.hpp's compact table, not
// ENUM_FORM_ID: ACTI 12, CONT 18, DOOR 19, LIGH 21, MISC 22, STAT 23, with the payload size kind above it.
//
// Each writer appends its record to `out` and returns true. When no change flag applies to the type the writer appends
// nothing and returns false, matching the engine's decision to emit no change form for an unchanged object.

// changeFlags bit 0x1 carries iFormFlags. STAT applies only that bit.
bool write_stat_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                       std::uint32_t formFlags);

// changeFlags bit 0x1 carries iFormFlags, bit 0x2 carries the u32 value.
bool write_misc_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                       std::uint32_t formFlags, std::uint32_t value);
bool write_ligh_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                       std::uint32_t formFlags, std::uint32_t value);

// changeFlags bit 0x1 carries iFormFlags, bit 0x4 carries the full name: u16 byte length, separator, bytes, separator.
bool write_acti_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                       std::uint32_t formFlags, std::string_view fullName);
