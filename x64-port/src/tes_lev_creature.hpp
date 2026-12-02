#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp" // BoundVolume, the 12-byte OBND shape

// TESLevCreature (LVLC, form type 44 -- form_type.hpp's 0x434c564c / "LVLC" case).
//
// Reference shape: TESBoundObject, TESLeveledList and TESModelTextureSwap, size 0x70. This port is a data class: it
// keeps the values another subsystem reads from the record - editor ID, model path, bound volume, the two leveled-list
// option bytes, the optional chance global, the entries and each entry's COED extra - and lets the compiler choose the
// size.
//
// Addresses (reference, fallout_shared/teslevcreature.cpp):
//   TESLevCreature::TESLevCreature          0x0050adf0  (sets type 0x2c/44, ClearData, initialization state true)
//   TESLevCreature::~TESLevCreature         0x0050aed0
//   TESLevCreature::InitItem                0x0050ad40
//   TESLevCreature::Load (pdb) / LoadForm   0x0050af60
//   TESLevCreature::Save                    0x0050a8e0
//   TESLevCreature::Copy                    0x0050b2e0
//   TESLevCreature::Compare                 0x0050b320
//   scalar deleting destructor              0x0050aea0
//
// LoadForm's switch reads EDID, OBND, LVLO, COED, LVLD, LVLF, LVLG, MODL/MODT/MODD/MOSD (TESModel::LoadModelData) and
// MODS (UnpackTextureSwapChunkData); it has no default case, so an unknown tag is skipped.
//
// The reference reads every fixed-width field through TESFile::GetChunkData, which copies at most the chunk size into a
// destination the caller has already zeroed. A short fixed chunk is therefore zero-filled, not rejected: only a broken
// subrecord frame is an error.

// One LVLO chunk, 12 bytes in the order the reference's LEVELED_OBJECT_FILE uses: a 16-bit level, two unused bytes, the
// 32-bit FormID and a 16-bit count followed by two unused bytes. COED is the ContainerItemExtra that belongs to the
// preceding LVLO; the reference ignores a COED with no preceding entry and clears its last-entry pointer after use.
struct LvlcEntryExtra
{
    FormId form = 0;                // COED +0x00, ContainerItemExtra::m_pForm
    std::uint32_t rankOrGlobal = 0; // COED +0x04, m_cRank / m_pGlobal union
    float health = 0.0f;            // COED +0x08, m_fHealth (0.0 after a zero-filled read)
};

static_assert(sizeof(LvlcEntryExtra) == 12, "COED is a 12-byte ContainerItemExtra");

struct LvlcEntry
{
    std::uint16_t level = 0; // LeveledObject::sLevel; LVLO +0x00
    FormId form = 0;         // LeveledObject::pForm;  LVLO +0x04
    std::uint16_t count = 0; // LeveledObject::m_sCount; LVLO +0x08
    LvlcEntryExtra extra;    // the COED that followed this LVLO
    bool hasExtra = false;
};

static_assert(offsetof(LvlcEntry, level) == 0x00, "LVLO level offset");
static_assert(offsetof(LvlcEntry, form) == 0x04, "LVLO FormID offset");
static_assert(offsetof(LvlcEntry, count) == 0x08, "LVLO count offset");

// What an LVLC record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct LvlcFields
{
    std::string editorId;            // EDID
    std::string model;               // MODL only
    BoundVolume bounds;              // OBND
    std::uint8_t listFlags = 0;      // LVLF; TESLeveledList::cLLFlags
    std::uint8_t chanceNone = 0;     // LVLD; TESLeveledList::cChanceNone
    FormId chanceGlobal = 0;         // LVLG; TESLeveledList::pChanceGlobal (0 when absent)
    std::vector<LvlcEntry> entries;  // LVLO in file order
    std::string error;
};

// LoadForm's switch plus the record's data. EDID, OBND, LVLD, LVLF, LVLO, COED, LVLG and MODL are decoded; MODT/MODD/
// MOSD/MODS are texture data, model flags and the texture-swap list, not a path, and are skipped. Unknown tags are
// skipped as the reference switch has no default case.
//   - LVLO is 12 bytes, COED 12, LVLG 4, OBND 12 and LVLD/LVLF 1.
//   - A short fixed chunk is zero-filled (GetChunkData copies only the bytes the chunk holds); it is not an error.
//   - Missing optional tags keep the TESLeveledList::InitializeComponent defaults (both option bytes 0, no entries, no
//     chance global) and an absent OBND leaves bounds.present false.
LvlcFields decode_lvlc(const std::uint8_t* payload, std::size_t size);

class TESLevCreature : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 44;
    TESLevCreature() noexcept { set_form_type(kFormType); }
    explicit TESLevCreature(LvlcFields fields);
    ~TESLevCreature() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    std::uint8_t list_flags() const noexcept { return listFlags_; }
    std::uint8_t chance_none() const noexcept { return chanceNone_; }
    FormId chance_global() const noexcept { return chanceGlobal_; }
    const std::vector<LvlcEntry>& entries() const noexcept { return entries_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::uint8_t listFlags_ = 0;
    std::uint8_t chanceNone_ = 0;
    FormId chanceGlobal_ = 0;
    std::vector<LvlcEntry> entries_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_lvlc_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 44 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_lvlc_form();
