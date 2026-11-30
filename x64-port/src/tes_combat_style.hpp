#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESCombatStyle (CSTY, form type 74). Reference size 0x108: TESForm (0x18) followed by three fixed blocks,
// m_kUnsignedIntArray16 (0x40) at 0x18, Data (0x5c) at 0x58 and AdvancedData (0x54) at 0xb4.
//
// Addresses: TESCombatStyle::TESCombatStyle 0x00505010, ResetFormData 0x005050d0, Load 0x00505180,
// Save 0x005053c0, Compare 0x00505550, Copy 0x005054b0, destructor 0x00505080.
//
// The retail Load switch (0x00505180) has exactly five cases:
//   EDID 0x44494445  C string (GetChunkData 0x200 into an alloca of the chunk size)
//   OBND 0x444e424f  readOBNDSubRecord, exactly 12 bytes; TESCombatStyle is not a TESBoundObject and has no member
//   CSTD 0x44545343  0x5c bytes -> StatsChunkData (23 uint32 words)
//   CSAD 0x44415343  0x54 bytes -> UInt32ChunkData (21 uint32 words)
//   CSSD 0x44535343  0x40 bytes -> UnsignedIntArray16 (16 uint32 words)
// There is no default case, so every other tag is skipped. The later-title tags (CSTF, CSMD, CSED, CSGD, CSME, CSMO,
// CSEP, CSOB, CSDI) are not read by this loader and are therefore not modelled here.
//
// The reference stores the three data chunks as opaque word arrays and only ever byte-swaps them; the port keeps those
// arrays verbatim rather than inventing named fields. The one semantic the loader adds is the legacy fixup: for form
// version < 12 it writes 1.0f over float words 8 and 11 of the CSSD array after the chunk loop.
//
// ResetFormData copies these blocks from the default combat style, or zeroes them when that form is absent. The port
// has no default style, so the defaults are zeros (the memset branch).

// Wire sizes of the three data chunks, from the Load calls to GetChunkData.
inline constexpr std::size_t kCombatStyleStatsBytes = 0x5c;    // CSTD
inline constexpr std::size_t kCombatStyleAdvancedBytes = 0x54; // CSAD
inline constexpr std::size_t kCombatStyleSimpleBytes = 0x40;   // CSSD

// FNV retail records are form version 15. The shared helper only distinguishes <12, so 15 selects the current path.
inline constexpr std::uint32_t kCombatStyleFormVersion = 15;

// CSTD: StatsChunkData / CombatStyleData. The reference defines it as `unsigned int data[23]`.
struct CombatStyleData
{
    static constexpr std::size_t kCount = 23;
    static constexpr std::size_t kWireSize = kCount * sizeof(std::uint32_t);
    std::array<std::uint32_t, kCount> data{};
};

// CSAD: UInt32ChunkData / AdvancedCombatStyleData, `unsigned int data[21]`.
struct AdvancedCombatStyleData
{
    static constexpr std::size_t kCount = 21;
    static constexpr std::size_t kWireSize = kCount * sizeof(std::uint32_t);
    std::array<std::uint32_t, kCount> data{};
};

// CSSD: UnsignedIntArray16 / SimpleCombatStyleData, `unsigned int data[16]`.
struct SimpleCombatStyleData
{
    static constexpr std::size_t kCount = 16;
    static constexpr std::size_t kWireSize = kCount * sizeof(std::uint32_t);
    std::array<std::uint32_t, kCount> data{};
};

static_assert(CombatStyleData::kWireSize == kCombatStyleStatsBytes);
static_assert(AdvancedCombatStyleData::kWireSize == kCombatStyleAdvancedBytes);
static_assert(SimpleCombatStyleData::kWireSize == kCombatStyleSimpleBytes);

// What a CSTY record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form.
struct CombatStyleFields
{
    std::string editorId;              // EDID
    CombatStyleData stats;             // CSTD
    AdvancedCombatStyleData advanced;  // CSAD
    SimpleCombatStyleData simple;      // CSSD
    std::string error;
};

// Decodes EDID, OBND, CSTD, CSAD and CSSD. Unknown tags are skipped, as the reference switch has no default case. A
// fixed-size chunk shorter than its reader is an error; a longer one keeps its leading bytes. formVersion selects the
// legacy CSSD fixup: below 12, words 8 and 11 hold 1.0f after loading.
CombatStyleFields decode_combat_style(const std::uint8_t* payload, std::size_t size,
                                      std::uint32_t formVersion = kCombatStyleFormVersion);

class TESCombatStyle final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 74;
    TESCombatStyle() noexcept { set_form_type(kFormType); }
    explicit TESCombatStyle(CombatStyleFields fields);
    ~TESCombatStyle() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const CombatStyleData& stats() const noexcept { return stats_; }
    const AdvancedCombatStyleData& advanced() const noexcept { return advanced_; }
    const SimpleCombatStyleData& simple() const noexcept { return simple_; }

private:
    std::string editorId_;
    CombatStyleData stats_;
    AdvancedCombatStyleData advanced_;
    SimpleCombatStyleData simple_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_combat_style_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 74 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_combat_style_form();
