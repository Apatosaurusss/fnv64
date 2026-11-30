#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESLevItem (LVLI, form type 52).
//
// Reference shape: TESBoundObject + TESLeveledList, size 0x4c. The port keeps the editor ID, the two one-byte
// TESLeveledList state bytes and the leveled entries in record order; the bounds are validated but not retained,
// because nothing in this port reads TESBoundObject from a leveled item yet.
//
// TESLevItem::LoadForm is 0x0050b560, the constructor 0x0050b400, InitItem 0x0050b890, Save 0x0050b530 and
// GetMaxLevelDifference 0x0050b8d0. LoadForm's switch has EDID, OBND, LVLO, COED, LVLD, LVLF and LVLG.
//
// The two state bytes are easy to mix up, so the reference settles it: TESLeveledList::Save (0x00488400) writes
// cChanceNone as LVLD and cLLFlags as LVLF. FNV records therefore use LVLD for "chance none" and LVLF for the flags,
// not the other way round. The port does not interpret the bits; the reference tests 0x01 in GetAllBelow, 0x02 in
// UsesAllEntries and 0x04 in GetUseAll.

// One LVLO chunk: 12 bytes in file order.
//   +0x00 unsigned short level      (LeveledObject::level; TESLeveledList::Save's TmpEndian::f0)
//   +0x02 2 bytes                   (padding in both the file struct and LeveledObject)
//   +0x04 FormId                    (LeveledObject::form; TmpEndian::f1)
//   +0x08 unsigned short count      (LeveledObject::count; TmpEndian::f2)
//   +0x0a 2 bytes                   (padding)
// Both level and count are unsigned in the reference (AddLeveledObject takes unsigned short for each).
struct LvliEntry
{
    std::uint16_t level = 0;   // LVLO +0x00, sLevel
    FormId formId = 0;         // LVLO +0x04, pForm
    std::uint16_t count = 0;   // LVLO +0x08, m_sCount
};

// What an LVLI record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct LvliFields
{
    std::string editorId;             // EDID
    std::uint8_t chanceNone = 0;      // LVLD, TESLeveledList::cChanceNone (one byte)
    std::uint8_t flags = 0;           // LVLF, TESLeveledList::cLLFlags (one byte)
    std::vector<LvliEntry> entries;   // every LVLO, in record order
    std::string error;
};

// LoadForm's switch: EDID, OBND (TESForm::readOBNDSubRecord), LVLO, COED, LVLD, LVLF and LVLG. The port handles
// EDID, OBND, LVLD, LVLF and LVLO; LVLG and COED are dropped until a TESGlobal link and ContainerItemExtra owner
// exist, and every unknown tag is ignored because the reference switch has no default case.
//   - A fixed-size chunk shorter than its reader is an error rather than a default: LVLD/LVLF under 1 byte,
//     LVLO under 12 bytes, and OBND under 12 bytes.
//   - Missing tags keep the TESLeveledList::InitializeComponent defaults (chance none 0, flags 0, no entries).
LvliFields decode_lvli(const std::uint8_t* payload, std::size_t size);

class TESLevItem final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 52;
    TESLevItem() noexcept { set_form_type(kFormType); }
    explicit TESLevItem(LvliFields fields);
    ~TESLevItem() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    std::uint8_t chance_none() const noexcept { return chanceNone_; }
    std::uint8_t flags() const noexcept { return flags_; }
    const std::vector<LvliEntry>& entries() const noexcept { return entries_; }

private:
    std::string editorId_;
    std::uint8_t chanceNone_ = 0;
    std::uint8_t flags_ = 0;
    std::vector<LvliEntry> entries_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_lvli_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 52 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_lvli_form();
