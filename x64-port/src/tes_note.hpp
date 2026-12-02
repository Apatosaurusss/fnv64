#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

class FormRegistry;

// BGSNote (form type 49, record NOTE).
//
// Reference shape: TESBoundObject + TESModel + TESFullName + TESIcon + BGSPickupPutdownSounds, with m_pText, pSpeaker,
// OwnerQuests, cType and bHasBeenRead at the tail; the factory table records 0x80 as the allocation size. The port keeps
// the values a note consumer reads - editor ID, bounds, full name, note data, sounds, owner quests and type-specific
// references - while storing every link as a fixed-width FormID.
//
// Entry points: BGSNote::Load 0x005e84e0, constructor 0x005e8060, SetNoteType 0x005e8f90, ResetFormData 0x005e8240,
// GetNoteType 0x005e8d40, ClearNoteData 0x005e8270, SaveNote 0x005e8300, LoadGame 0x005e9480 and Revert 0x005e94d0.
//
// Load's switch, with the tag values the reference cases compile to:
//   EDID 0x44494445  editor id; the reference copies the chunk with GetChunkData(buffer, 0x200).
//   OBND 0x444e424f  TESBoundObject::readOBNDSubRecord, 12 bytes.
//   FULL 0x4c4c5546  TESFullName::LoadFullNameChunk, a C string.
//   MODL 0x4c444f4d  TESModel::LoadModelData, the .nif path. MODT 0x54444f4d is the model texture list and is skipped.
//   ICON 0x4e4f4349  TESTexture::ReadTextureData (0x0048e3d0), one leading '\' stripped; also the type-2 note image.
//   MANY 0x4d414e59  pickup sound FormID (BGSPickupPutdownSounds).
//   MANZ 0x4d414e5a  putdown sound FormID.
//   DATA 0x41544144  the note type byte. The reference reads exactly one byte into cType and calls SetNoteType.
//   MANO 0x4d414e4f  owner quest FormID, inserted at the list head.
//   MANX 0x4d414e58  image-note texture name, assigned to GetNoteImage() when the type is NT_IMAGE.
//   type 0 / MANS 0x4d414e53  sound FormID (GetNoteSound/SetNoteSound).
//   type 1 / MANT 0x4d414e54  note text. TESDescription::ReadDescriptionFromFile stores the chunk offset, so the text
//                              itself is the chunk payload; this class keeps it as a string.
//   type 2 / ICON            the note image (IsChunkTypeIcon 0x0048e3b0 only recognises ICON).
//   type 3 / MANS, MANT      speaker (TESActorBase) and topic (TESTopic) FormIDs.
//
// TNAM and DESC are accepted as text aliases for callers that use the later-game names; FNV NOTE text is MANT 0x4d414e54,
// and DESC is not a case in the reference switch. Unknown tags are skipped, as the switch has no default case.
//
// NOTE references remain FormIDs in this x64 model. The speaker is represented by its ID and validated against NPC_/CREA
// form types; the data model never stores a native pointer.
//
// bHasBeenRead is not serialized in the plugin record. The reference sets it from save-game change flag 0x80000000 in
// LoadGame (0x005e9480) and Revert (0x005e94d0), so decode_note leaves it false; the field is exposed so a save loader
// can assign it.

// What a NOTE record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct NoteFields
{
    std::string editorId;              // EDID
    BoundVolume bounds;                // OBND
    std::string fullName;              // FULL
    std::uint8_t noteType = 0;         // DATA byte 0; NOTE_TYPE (0 sound, 1 text, 2 image, 3 voice)
    std::uint8_t flags = 0;            // DATA byte 1 when present; FNV Load only reads byte 0
    std::string text;                  // MANT (also TNAM/DESC aliases); the chunk payload, not a file offset
    std::string texture;               // ICON or MANX; leading '\' stripped like TESTexture::ReadTextureData
    std::string model;                 // MODL only; MODT/MODD/MOSD/MODS are model data
    FormId pickupSound = 0;            // MANY
    FormId putdownSound = 0;           // MANZ
    std::vector<FormId> ownerQuests;    // MANO, reverse file order from BSSimpleList::AddHead
    FormId noteSound = 0;               // MANS for type 0
    FormId noteTopic = 0;               // MANT FormID for type 3
    FormId noteSpeaker = 0;             // MANS FormID for type 3
    bool hasBeenRead = false;          // save-game state (change flag 0x80000000), never a plugin subrecord
    std::string error;
};

// Decodes EDID, OBND, FULL, DATA, ICON, MANY, MANZ, MANO, MANX, MANS, type-dependent MANT and MODL. Unknown tags are
// ignored. OBND reads 12 bytes; FormID chunks read 4; DATA reads at least one byte. A second DATA byte, when present, is
// kept as flags (the FNV reader stops after the type byte, so it is optional).
NoteFields decode_note(const std::uint8_t* payload, std::size_t size);

class BGSNote : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 49;
    BGSNote() noexcept { set_form_type(kFormType); }
    explicit BGSNote(NoteFields fields);
    ~BGSNote() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::uint8_t note_type() const noexcept { return noteType_; }
    std::uint8_t note_flags() const noexcept { return flags_; }
    const std::string& text() const noexcept { return text_; }
    const std::string& texture() const noexcept { return texture_; }
    const std::string& model() const noexcept { return model_; }
    FormId pickup_sound() const noexcept { return pickupSound_; }
    FormId putdown_sound() const noexcept { return putdownSound_; }
    const std::vector<FormId>& owner_quests() const noexcept { return ownerQuests_; }
    FormId note_sound() const noexcept { return noteSound_; }
    FormId note_topic() const noexcept { return noteTopic_; }
    FormId note_speaker() const noexcept { return noteSpeaker_; }
    bool has_been_read() const noexcept { return hasBeenRead_; }
    // SetSoundNotePlayed / the save-game change flag 0x80000000. The plugin record has no tag for this.
    void set_has_been_read(bool read) noexcept { hasBeenRead_ = read; }

    // ClearNoteData / ResetFormData shape: an empty note is type 0 (NT_SOUND) with no data.
    void reset() noexcept;
    void assign(const NoteFields& fields);

    struct ReferenceResolution
    {
        bool alreadyInitialized = false;
        std::size_t missingOwnerQuests = 0;
        bool missingPickupSound = false;
        bool missingPutdownSound = false;
        bool missingNoteSound = false;
        bool missingTopic = false;
        bool missingSpeaker = false;
        std::string error;
    };
    // Typed reference portion of BGSNote::InitItem; call after FormIDs are mapped to active load order.
    ReferenceResolution resolve_references(FormRegistry& registry);

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string fullName_;
    std::uint8_t noteType_ = 0;
    std::uint8_t flags_ = 0;
    std::string text_;
    std::string texture_;
    std::string model_;
    FormId pickupSound_ = 0;
    FormId putdownSound_ = 0;
    std::vector<FormId> ownerQuests_;
    FormId noteSound_ = 0;
    FormId noteTopic_ = 0;
    FormId noteSpeaker_ = 0;
    bool hasBeenRead_ = false;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_note_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 49 with the factory. Safe to call more than once; a duplicate registration is refused.
void register_note_form();
