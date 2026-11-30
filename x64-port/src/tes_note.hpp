#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// BGSNote (form type 49, record NOTE).
//
// Reference shape: TESBoundObject + TESModel + TESFullName + TESIcon + BGSPickupPutdownSounds, with m_pText, pSpeaker,
// OwnerQuests, cType and bHasBeenRead at the tail; the factory table records 0x80 as the allocation size. The port keeps
// the values a note consumer reads - editor id, full name, the type/flags byte pair, the type-specific text or texture,
// the model path and the read state - and lets the compiler choose the size.
//
// Entry points: BGSNote::Load 0x005e84e0, constructor 0x005e8060, SetNoteType 0x005e8f90, ResetFormData 0x005e8240,
// GetNoteType 0x005e8d40, ClearNoteData 0x005e8270, SaveNote 0x005e8300, LoadGame 0x005e9480 and Revert 0x005e94d0.
//
// Load's switch, with the tag values the reference cases compile to:
//   EDID 0x44494445  editor id; the reference copies the chunk with GetChunkData(buffer, 0x200).
//   OBND 0x444e424f  TESBoundObject::readOBNDSubRecord; not kept by this data-only class (see the note below).
//   FULL 0x4c4c5546  TESFullName::LoadFullNameChunk, a C string.
//   MODL 0x4c444f4d  TESModel::LoadModelData, the .nif path. MODT 0x54444f4d is the model texture list and is skipped.
//   ICON 0x4e4f4349  TESTexture::ReadTextureData (0x0048e3d0), one leading '\' stripped; also the type-2 note image.
//   MANY 0x4d414e59  pickup sound FormID (BGSPickupPutdownSounds); dropped here.
//   MANZ 0x4d414e5a  putdown sound FormID; dropped here.
//   DATA 0x41544144  the note type byte. The reference reads exactly one byte into cType and calls SetNoteType.
//   MANO 0x4d414e4f  owner quest FormID, appended to OwnerQuests; dropped here.
//   MANX 0x4d414e58  image-note texture name, assigned to GetNoteImage() when the type is NT_IMAGE.
//   type 0 / MANS 0x4d414e53  sound FormID (GetNoteSound/SetNoteSound); dropped here.
//   type 1 / MANT 0x4d414e54  note text. TESDescription::ReadDescriptionFromFile stores the chunk offset, so the text
//                              itself is the chunk payload; this class keeps it as a string.
//   type 2 / ICON            the note image (IsChunkTypeIcon 0x0048e3b0 only recognises ICON).
//   type 3 / MANS, MANT      speaker (TESActorBase) and topic (TESTopic) FormIDs; dropped here.
//
// TNAM and DESC are accepted as text aliases for callers that use the later-game names; FNV NOTE text is MANT 0x4d414e54,
// and DESC is not a case in the reference switch. Unknown tags are skipped, as the switch has no default case.
//
// OBND, the pickup/putdown sounds, owner quests, the type-0 sound and the type-3 topic/speaker are not part of this data
// class; a caller that needs the bound volume or the FormID links should extend NoteFields rather than repurpose these
// fields.
//
// bHasBeenRead is not serialized in the plugin record. The reference sets it from save-game change flag 0x80000000 in
// LoadGame (0x005e9480) and Revert (0x005e94d0), so decode_note leaves it false; the field is exposed so a save loader
// can assign it.

// What a NOTE record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct NoteFields
{
    std::string editorId;              // EDID
    std::string fullName;              // FULL
    std::uint8_t noteType = 0;         // DATA byte 0; NOTE_TYPE (0 sound, 1 text, 2 image, 3 voice)
    std::uint8_t flags = 0;            // DATA byte 1 when present; FNV Load only reads byte 0
    std::string text;                  // MANT (also TNAM/DESC aliases); the chunk payload, not a file offset
    std::string texture;               // ICON or MANX; leading '\' stripped like TESTexture::ReadTextureData
    std::string model;                 // MODL only; MODT/MODD/MOSD/MODS are model data
    bool hasBeenRead = false;          // save-game state (change flag 0x80000000), never a plugin subrecord
    std::string error;
};

// Decodes EDID, FULL, DATA, MANT/TNAM/DESC, ICON, MANX and MODL. Unknown tags are ignored. DATA is the one fixed-size
// chunk the reference reads; an empty DATA chunk is a malformed record rather than a default. A second DATA byte, when
// present, is kept as flags (the FNV reader stops after the type byte, so it is optional).
NoteFields decode_note(const std::uint8_t* payload, std::size_t size);

class BGSNote : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 49;
    BGSNote() noexcept { set_form_type(kFormType); }
    explicit BGSNote(NoteFields fields);
    ~BGSNote() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::uint8_t note_type() const noexcept { return noteType_; }
    std::uint8_t note_flags() const noexcept { return flags_; }
    const std::string& text() const noexcept { return text_; }
    const std::string& texture() const noexcept { return texture_; }
    const std::string& model() const noexcept { return model_; }
    bool has_been_read() const noexcept { return hasBeenRead_; }
    // SetSoundNotePlayed / the save-game change flag 0x80000000. The plugin record has no tag for this.
    void set_has_been_read(bool read) noexcept { hasBeenRead_ = read; }

    // ClearNoteData / ResetFormData shape: an empty note is type 0 (NT_SOUND) with no data.
    void reset() noexcept;
    void assign(const NoteFields& fields);

private:
    std::string editorId_;
    std::string fullName_;
    std::uint8_t noteType_ = 0;
    std::uint8_t flags_ = 0;
    std::string text_;
    std::string texture_;
    std::string model_;
    bool hasBeenRead_ = false;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_note_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 49 with the factory. Safe to call more than once; a duplicate registration is refused.
void register_note_form();
