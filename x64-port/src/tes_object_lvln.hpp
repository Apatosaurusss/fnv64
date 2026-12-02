#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESLevCharacter (form type 45, LVLN).
//
// Reference shape: TESBoundAnimObject, TESLeveledList, TESModelTextureSwap and a TESActorBase* template; the reference
// asserts 0x70. This port is a data class: it keeps the values another subsystem reads from the record - editor ID, the
// two leveled-list option bytes and the entries - and lets the compiler choose the size.
//
// The record loader is TESLevCharacter::LoadForm (0x0050a930, the vtable slot the reference also names Load). The
// constructor (0x0050a770) clears the components, TESLeveledList::InitializeComponent (0x00487740) zeroes cChanceNone,
// cLLFlags and pChanceGlobal, so both option bytes start at zero.

// One LVLO entry. On disk it is 12 bytes in the order the reference's LEVELED_OBJECT_FILE uses: a 16-bit level, two
// unused bytes, the 32-bit FormID and a 16-bit count followed by two unused bytes. LeveledObject keeps the same three
// values (sLevel, pForm, m_sCount).
struct LvlnEntry
{
    std::uint16_t level = 0; // LeveledObject::sLevel; LVLO +0x00
    FormId form = 0;         // LeveledObject::pForm; LVLO +0x04
    std::uint16_t count = 0; // LeveledObject::m_sCount; LVLO +0x08
};

static_assert(sizeof(LvlnEntry) == 12, "LVLO is a 12-byte chunk");
static_assert(offsetof(LvlnEntry, level) == 0x00, "LVLO level offset");
static_assert(offsetof(LvlnEntry, form) == 0x04, "LVLO FormID offset");
static_assert(offsetof(LvlnEntry, count) == 0x08, "LVLO count offset");

// What an LVLN record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct LvlnFields
{
    std::string editorId;           // EDID
    std::uint8_t listFlags = 0;     // LVLF; TESLeveledList::cLLFlags (GetAllBelow/UsesAllEntries/GetUseAll)
    std::uint8_t chanceNone = 0;    // LVLD; TESLeveledList::cChanceNone (GetChanceNone)
    std::vector<LvlnEntry> entries; // LVLO in file order
    std::string error;
};

// LoadForm's switch accepts EDID, OBND, LVLO/COED, LVLD, LVLF, LVLG, MODL/MODT/MOSD/MODD and MODS and has no default
// case, so an unknown tag is skipped. The data class handles EDID, LVLO, LVLD and LVLF:
//   - LVLO shorter than 12 bytes and an empty LVLD or LVLF are structural errors; the reference reads those widths
//     unconditionally.
//   - LVLO entries are appended in file order, as AddLeveledObject does.
//   - COED (ContainerItemExtra for the preceding entry), LVLG (chance global), OBND (bound volume) and the model tags
//     are dropped; this class carries no extra, global, bound or model data.
//   - Missing optional tags keep their defaults.
LvlnFields decode_lvln(const std::uint8_t* payload, std::size_t size);

class TESLevCharacter : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 45;
    TESLevCharacter() noexcept { set_form_type(kFormType); }
    explicit TESLevCharacter(LvlnFields fields);
    ~TESLevCharacter() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    std::uint8_t list_flags() const noexcept { return listFlags_; }
    std::uint8_t chance_none() const noexcept { return chanceNone_; }
    const std::vector<LvlnEntry>& entries() const noexcept { return entries_; }

private:
    std::string editorId_;
    std::uint8_t listFlags_ = 0;
    std::uint8_t chanceNone_ = 0;
    std::vector<LvlnEntry> entries_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_lvln_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 45 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_lvln_form();
