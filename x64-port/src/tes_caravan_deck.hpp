#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESCaravanDeck (record CDCK, form type 117 = 0x75).
//
// Reference shape (include/TESCaravanDeck.h, PDB size 0x2c): TESForm, TESFullName, then two members
//   +0x24 BSSimpleList<TESCaravanCard*>* m_pCardListHeadCur
//   +0x28 CaravanDeckData data                (one int, m_iValue)
// The reference asserts sizeof(TESCaravanDeck) == 44, offsetof(m_pCardListHeadCur) == 36 and offsetof(data) == 40.
// The port keeps the record-owned values - editor id, full name, the one dword and the card FormIDs - and lets the
// compiler choose the class size. The card pointers and the list object are runtime state owned by the form registry,
// not by the record.
//
// Addresses: constructor 0x0059b880, ResetFormData 0x0059b9f0, Load 0x0059bb50 (510 bytes), GetCardList 0x0059bb30,
// GetDeckData 0x004610d0, Compare 0x0059be50.
//
// The constructor sets form type 0x75 and calls ResetFormData, which allocates an empty BSSimpleList and zeroes
// data.m_iValue. A fresh port object therefore holds no cards and a value of 0.
//
// TESCaravanDeck::Load's switch has exactly five cases:
//
//   EDID 0x44494445  editor id. Load alloca's GetChunkSize() bytes and calls GetChunkData(buffer, 0x200); a chunk
//                    longer than 512 bytes is cut to 511 bytes with a forced terminator, as in the other ported
//                    readers, so the editor id is capped at 511 characters.
//   OBND 0x444e424f  readOBNDSubRecord. TESCaravanDeck owns no bounds member (0x2c - 0x24 is the list pointer and
//                    the one-int data block), so the call resolves to the TESForm default and the 12 bytes go
//                    nowhere. The tag is accepted and dropped here as well.
//   FULL 0x4c4c5546  TESFullNameLoader::LoadFullNameChunk. GetChunkData(buffer, 0) reads the whole chunk, so the
//                    width is variable; a zero-length chunk calls SetName(0) and clears the name.
//   DATA 0x41544144  ReadTypedData(apFile, &data, 4) - exactly four bytes into CaravanDeckData. A short chunk copies
//                    what it has and leaves the rest of the zero-initialised member alone.
//   CARD 0x44524143  one unsigned int FormID, exactly four bytes. The reference remaps it for the file, resolves it
//                    with TESForm::GetFormByID, casts to TESCaravanCard*, then SetItem()s the first card and AddHead()s
//                    every later one.
//
// There is no default case, so any other tag is skipped. Load also runs RegionDataEntry::Endian over the data block
// after DATA when the file requires endian conversion; that is a single 32-bit swap, and the port is little-endian, so
// it never swaps. The CARD case's RemapFormIDForFile/GetFormByID/dynamic cast is registry work: the port stores the raw
// file-local FormID, as it does for every other ported record reference.
//
// List order: the reference AddHead()s each resolved card, so its in-memory list traverses in the reverse of record
// order; this data class stores record order (as the port does for ESCE, the climate weather list and the region
// point list) so the serialized sequence stays reproducible.

// CaravanDeckData: the DATA block, one signed 32-bit value at offset 0.
struct CaravanDeckData
{
    static constexpr std::size_t kSize = 4;

    std::int32_t value = 0;   // +0x00 m_iValue
};

static_assert(sizeof(CaravanDeckData) == CaravanDeckData::kSize, "CDCK DATA must stay 4 bytes");
static_assert(offsetof(CaravanDeckData, value) == 0, "CDCK DATA value offset");

// What a CDCK record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct CaravanDeckFields
{
    std::string editorId;        // EDID
    std::string fullName;        // FULL
    CaravanDeckData data;        // DATA, four bytes
    std::vector<FormId> cards;   // CARD, one FormID per chunk, in record order
    std::string error;
};

// Decodes EDID, OBND, FULL, DATA and CARD. OBND is accepted and dropped (TESCaravanDeck has no bounds member).
// Unknown tags are ignored, as the reference switch has no default case. Short DATA and CARD chunks zero-fill the
// bytes they do not supply, matching GetChunkData's copy into a cleared destination.
CaravanDeckFields decode_caravan_deck(const std::uint8_t* payload, std::size_t size);

class TESCaravanDeck final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 117;
    static constexpr std::size_t kEditorIdBytes = 512;            // GetChunkData(editorID, 0x200)
    static constexpr std::size_t kDataBytes = CaravanDeckData::kSize;
    static constexpr std::size_t kCardIdBytes = sizeof(FormId);

    TESCaravanDeck() noexcept { set_form_type(kFormType); }
    explicit TESCaravanDeck(CaravanDeckFields fields);
    ~TESCaravanDeck() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const CaravanDeckData& data() const noexcept { return data_; }
    std::int32_t value() const noexcept { return data_.value; }
    // CARD FormIDs in record order (the reference list is the reverse; see the note above).
    const std::vector<FormId>& cards() const noexcept { return cards_; }

private:
    std::string editorId_;
    std::string fullName_;
    CaravanDeckData data_;
    std::vector<FormId> cards_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_caravan_deck_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 117 with the factory. Safe to call more than once; register_form_constructor refuses a duplicate.
void register_caravan_deck_form();
