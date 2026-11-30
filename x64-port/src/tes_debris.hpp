#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// BGSDebris (DEBR, form type 82 / 0x52), the data half of a destruction stage's debris list.
//
// Reference shape (include/BGSDebris.h): TESForm + BGSPreloadable + BSSimpleList<DebrisModelEntry*> DataList,
// reference size 0x24. The port keeps the record-owned values - the editor ID and the debris model entries - and lets
// the compiler choose the class size. The BGSPreloadable base, the runtime FileEntryList model data, and the
// spawn/copy/compare/save entry points are not carried.
//
// Entry points: BGSDebris::BGSDebris 0x004f9cd0, ClearData 0x004f9e30, LoadForm 0x004f9f10,
// AddDebrisData 0x004fa500, InsertDebrisIfValid 0x004fa610, DebrisSortFunction 0x004fa4b0,
// WriteDebrisEntries 0x004fa1a0, QueueResourceLoad 0x004fa970, CopyFrom 0x004fa2f0, Compare 0x004fa390,
// GetDataList/GetData 0x00409140 and the destructor 0x004f9db0.
//
// LoadForm first asks the file for the form type and returns false unless it is 0x52. Its switch has four cases and no
// default, so every other tag is skipped:
//   EDID 0x44494445  editor id. The reference alloca's GetChunkSize() bytes and asks GetChunkData for 512, so the
//                    chunk is read as a C string; the terminator is optional and an embedded NUL ends the value.
//   OBND 0x444e424f  TESForm::readOBNDSubRecord, 12 bytes (min/max int16[3]). BGSDebris has no bound-data member,
//                    so the value is read and dropped. A short chunk zero-fills the rest of those 12 bytes.
//   DATA 0x41544144  one debris model entry, in file order: u8 chance, a NUL-terminated model path, and an optional
//                    u8 flags byte after the terminator. AddDebrisData refuses a zero chance or an empty path, so such
//                    an entry is not added to the list. A short chunk zero-fills: a missing flags byte is 0, and a
//                    path without a terminator is the whole remainder of the chunk. Each DATA chunk carries one entry;
//                    a second entry concatenated in the same chunk is not read by the reference.
//   MODL 0x54444f4d  FileEntryList::Load (0x00489940): a list of 24-byte model texture entries attached to the most
//                    recently added entry, or to a temporary unfiled list when there is none. The port drops it; the
//                    caller's model path comes from DATA, not from this chunk. A MODL size that is not a multiple of
//                    24 is ignored by FileEntryList::Load.
//
// AddDebrisData inserts through BSSimpleList::Insert with DebrisSortFunction, which orders the list by decreasing
// chance and then by ascending path. The port reproduces that order after decoding, because SpawnDebris and
// WriteDebrisEntries walk the list in that order.

// One DATA model list entry. On disk the entry is variable-width: the leading chance byte, the model path C string,
// then the optional flags byte. The reference also owns a FileEntryList of model textures filled from MODL; that
// runtime model data is not retained here.
struct DebrisModelEntry
{
    std::string path;            // DATA model path, as read (no leading-backslash strip)
    std::uint8_t chance = 0;     // DATA leading byte, percentage
    std::uint8_t flags = 0;      // DATA trailing byte; zero when the chunk ends at the path terminator
};

static_assert(sizeof(std::uint8_t) == 1, "DEBR chance and flags are one byte");

// What a DEBR record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct DebrisFields
{
    std::string editorId;                   // EDID
    std::vector<DebrisModelEntry> models;   // DATA entries, in the reference's sorted list order
    std::string error;
};

// LoadForm's switch: EDID, OBND, DATA and MODL. Unknown tags are ignored, as the reference switch has no default case.
// Missing EDID/DATA keep the constructor defaults (empty editor ID, empty list). OBND is read and dropped; a short OBND
// zero-fills its 12-byte reader rather than failing. An empty DATA chunk adds no entry. Broken subrecord framing is an
// error from the shared walk.
DebrisFields decode_debris(const std::uint8_t* payload, std::size_t size);

class BGSDebris final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 82;

    // TESForm::readOBNDSubRecord consumes two int16[3] corners.
    static constexpr std::size_t kObndBytes = 12;
    // FileEntryList::Load splits MODL into 24-byte texture entries and ignores any remainder.
    static constexpr std::size_t kModelTextureEntryBytes = 24;

    BGSDebris() noexcept { set_form_type(kFormType); }
    explicit BGSDebris(DebrisFields fields);
    ~BGSDebris() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    // GetDataList/GetData: the same entries, ordered by decreasing chance then ascending path.
    const std::vector<DebrisModelEntry>& data() const noexcept { return models_; }

private:
    std::string editorId_;
    std::vector<DebrisModelEntry> models_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_debris_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 82 with the factory. Safe to call more than once; a duplicate registration is refused.
void register_debris_form();
