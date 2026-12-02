#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESLevSpell (LVSP, form type 76 / 0x4c).
//
// Reference shape: TESBoundObject + TESLeveledList, size 0x4c. The constructor is 0x0050b8f0, LoadForm is
// 0x0050ba30 and the destructor is 0x0050b9b0. This port is a data class: it keeps the values another subsystem reads
// from the record - editor ID, the two leveled-list option bytes and the entries - and lets the compiler choose the
// size. The bound volume and the chance global are not retained, because nothing in this port reads TESBoundObject or
// resolves a TESGlobal from a leveled spell yet.
//
// TESLevSpell::LoadForm checks GetTESForm against 0x4c first, so only a type-76 record reaches the switch. The switch
// has EDID, OBND, LVLO, COED, LVLD, LVLF and LVLG and no default case, so any other tag is skipped. Missing tags keep
// the TESLeveledList::InitializeComponent (0x00487740) defaults: cChanceNone and cLLFlags zero, no entries.

// One LVLO entry. On disk it is 12 bytes in the reference's LEVELED_OBJECT_FILE order:
//   +0x00 unsigned short level      (LeveledFormEntry::sLevel; TESLeveledList::Save's TmpEndian::f0)
//   +0x02 2 unused bytes            (alignment padding in the file struct and LeveledObject)
//   +0x04 FormId                    (LeveledFormEntry::pForm; TmpEndian::f1)
//   +0x08 unsigned short count      (LeveledFormEntry::m_sCount; TmpEndian::f2)
//   +0x0a 2 unused bytes            (alignment padding)
// LoadForm memset's a 12-byte object and asks GetChunkData for 0xc, so a short chunk leaves the rest zero.
struct LvspEntry
{
    std::uint16_t level = 0;  // LVLO +0x00, sLevel
    FormId formId = 0;        // LVLO +0x04, pForm
    std::uint16_t count = 0;  // LVLO +0x08, m_sCount
};

static_assert(sizeof(LvspEntry) == 12, "LVLO is a 12-byte chunk");
static_assert(offsetof(LvspEntry, level) == 0x00, "LVLO level offset");
static_assert(offsetof(LvspEntry, formId) == 0x04, "LVLO FormID offset");
static_assert(offsetof(LvspEntry, count) == 0x08, "LVLO count offset");

// What an LVSP record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct LvspFields
{
    std::string editorId;            // EDID
    std::uint8_t chanceNone = 0;     // LVLD; TESLeveledList::cChanceNone (GetChanceNone)
    std::uint8_t flags = 0;          // LVLF; TESLeveledList::cLLFlags (GetAllBelow/UsesAllEntries/GetUseAll)
    std::vector<LvspEntry> entries;  // every LVLO, in record order
    std::string error;
};

// LoadForm's switch reads these tags:
//   EDID  the editor ID C string (the reference allocates the chunk size and asks GetChunkData for 0x200).
//   OBND  the 12-byte bound volume, read and dropped.
//   LVLO  a 12-byte entry, appended in file order as AddLeveledObject does. A short chunk is zero-filled, as the
//         reference's memset-then-GetChunkData does.
//   COED  the preceding entry's ContainerItemExtra, read and dropped.
//   LVLD  one byte, cChanceNone. A short chunk leaves the default zero.
//   LVLF  one byte, cLLFlags. A short chunk leaves the default zero.
//   LVLG  a 4-byte chance-global reference, read and dropped.
// A tag absent from the switch is skipped. Broken subrecord framing (a truncated header or an overlong chunk) is an
// error from the shared walk. LVLO is the only tag whose width has to be zero-filled from the file data itself.
LvspFields decode_lvsp(const std::uint8_t* payload, std::size_t size);

class TESLevSpell final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 76;
    TESLevSpell() noexcept { set_form_type(kFormType); }
    explicit TESLevSpell(LvspFields fields);
    ~TESLevSpell() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    std::uint8_t chance_none() const noexcept { return chanceNone_; }
    std::uint8_t flags() const noexcept { return flags_; }
    const std::vector<LvspEntry>& entries() const noexcept { return entries_; }

private:
    std::string editorId_;
    std::uint8_t chanceNone_ = 0;
    std::uint8_t flags_ = 0;
    std::vector<LvspEntry> entries_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_lvsp_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 76 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_lvsp_form();
