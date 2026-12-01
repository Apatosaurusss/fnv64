#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class SaveNumericIdMap;
struct SavedFactionChange;

// Emitters for the change-form records of the first ported base-object types. A record has the BGSSaveLoadFormHeader
// shape (9 bytes: packed 24-bit FormID table index, little-endian change flags, size-kind/type byte, version) followed
// by a width-prefixed payload length and the payload itself. Every payload field ends with the 0x7C separator, and the
// length counts those separators.
//
// The save-type index is the low six bits of the type byte and indexes save_form_type.hpp's compact table, not
// ENUM_FORM_ID: REFR 0, ACTI 12, LIGH 21, MISC 22, STAT 23, FACT 34, with the payload size kind above it.
//
enum class SaveChangeWriteResult
{
    Written,
    Omitted,
    Unsupported,
};

// Writers report Written, Omitted (no flags), or Unsupported (unknown flags/fields) so callers cannot confuse omitted
// save data with a successfully serialized record.

// changeFlags bit 0x1 carries iFormFlags. STAT applies only that bit.
SaveChangeWriteResult write_stat_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags);

// changeFlags bit 0x1 carries iFormFlags, bit 0x2 carries the u32 value.
SaveChangeWriteResult write_misc_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags, std::uint32_t value);
SaveChangeWriteResult write_ligh_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags, std::uint32_t value);

// changeFlags bit 0x1 carries iFormFlags, bit 0x4 carries the full name: u16 byte length, separator, bytes, separator.
SaveChangeWriteResult write_acti_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags,
                                        std::string_view fullName);

// REFR writes base form flags (0x1) and object scale (0x10); 0x200000 and 0x400000 are header-only state changes in
// TESObjectREFR::SaveGame. Other REFR flags require extra-data, inventory, or animation serializers and are Unsupported.
SaveChangeWriteResult write_refr_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags, float scale);
// FACT fields follow TESFaction::SaveGame: base flags, reactions, faction data, then crime counts.
SaveChangeWriteResult write_faction_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                           std::uint32_t changeFlags, const SavedFactionChange& faction);

// One record of the change-form section. `type` is the compact save-type index written into the header (REFR 0,
// ACTI 12, LIGH 21, MISC 22, STAT 23, FACT 34), not ENUM_FORM_ID. `tableIndex` is a 24-bit packed reference.
struct SaveChangeRecord
{
    std::uint8_t type = 0;
    std::uint32_t tableIndex = 0;
    std::uint32_t changeFlags = 0;
    std::uint32_t formFlags = 0;
    std::uint32_t value = 0;       // MISC and LIGH only
    std::string_view fullName;     // ACTI only
    float scale = 1.0f;            // REFR only
    const SavedFactionChange* faction = nullptr; // FACT only; caller owns it through assembly
};

// `location` is the 110-byte location block written after the plugin list. The assembler rewrites the five offsets it
// owns and preserves every other byte.
struct SaveChangeSection
{
    std::vector<std::uint8_t> location;
    std::vector<std::uint8_t> bytes;
    std::uint32_t count = 0;
    std::string error;
};

// Null -> 0. A save-created 0xFFxxxxxx with a low 24-bit value below 0x800000 -> 0x800000 | value. Otherwise the first
// 1-based index of formId in the saved table, scanning at most 0x7fffff entries; nothing when it is absent.
std::optional<std::uint32_t> resolve_save_ref(const std::vector<std::uint32_t>& table, std::uint32_t formId);

// Port of BGSNumericIDIndex::SetNumericID: map (or pass through) the FormID, mark 0xFF-prefixed IDs as created,
// and return the low 24 bits written big-endian into a change-form header. `formIdExists` comes from the caller's
// x64 data-handler lookup.
std::optional<std::uint32_t> resolve_save_numeric_ref(SaveNumericIdMap& ids, std::uint32_t formId,
                                                       bool formIdExists);

// Appends one record for each entry the masked writer accepts, then rewrites the location block: +0x0c = sectionStart,
// +0x10 = section end, +0x1c = emitted count, with +0x00/+0x04 shifted by the size delta. A writer that reports nothing
// to save omits that record without failing or counting it. On failure `error` is set and `location` is untouched.
bool assemble_save_change_section(SaveChangeSection& section, std::uint32_t sectionStart,
                                  const std::vector<SaveChangeRecord>& records);
