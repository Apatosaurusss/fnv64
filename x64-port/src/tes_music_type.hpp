#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// BGSMusicType (MUSC, form type 102).
//
// Reference shape (include/BGSMusicType.h, reference size 0x34): TESForm + TESSoundFile, then three members:
//   +0x24 float fAttenuation                         record tag ANAM (old name fVolumeScale)
//   +0x28 BSSimpleList<MusicTrack*> pMusicFileList   runtime track list (BuildFileList, not a record tag)
//   +0x30 unsigned int iLastSelection                runtime track index (InitItem, not a record tag)
// The port keeps the record-owned values and lets the compiler choose the class size.
//
// Entry points: constructor 0x00591200, destructor 0x00591320, ClearData 0x005913b0, Load 0x00591550,
// InitItem 0x00591410, UpdateLoadingStatusCallback/BuildFileList 0x005917b0, Save 0x005916b0,
// Copy 0x005916f0, Compare 0x00591740, GetLooping 0x00830050, GetAttenuation 0x00830080.
//
// BGSMusicType::Load's switch, with the width each reader consumes:
//   EDID 0x44494445  editor id; variable width (Load asks GetChunkData for 0x200 bytes)
//   OBND 0x444e424f  TESForm::readOBNDSubRecord, 12 bytes (two int16[3] corners). BGSMusicType has no bound-data
//                    component of its own, so the port checks the width but keeps no corners.
//   FNAM 0x4d414e46  the music file path (TESSoundFile::SetSoundFile); the whole chunk, terminator optional
//   ANAM 0x4d414e41  fAttenuation, exactly 4 bytes (float); a positive value makes the track loop
//
// There is no flags/duration word in the FNV MUSC layout: the record is EDID, FNAM, ANAM, and Load has no other
// case. PNAM (flags) and DNAM/ENAM (times) belong to MediaSet, not to BGSMusicType, so they are ordinary unknown
// tags here and are skipped rather than read at an invented width.

// What a MUSC record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct MusicTypeFields
{
    std::string editorId;              // EDID
    std::string soundFile;             // FNAM, the .mp3 path handed to TESSoundFile::SetSoundFile
    float attenuation = 0.0f;          // ANAM, decibels; positive values loop
    std::string error;
};

// Decodes EDID, OBND, FNAM and ANAM. Unknown tags are ignored, as the reference switch has no default case.
// ANAM is copied into a zeroed 4-byte word, so a short chunk zero-fills the tail; OBND shorter than 12 bytes is a
// malformed record (the same guard the other ported readers use for the shared bound-data chunk).
MusicTypeFields decode_music_type(const std::uint8_t* payload, std::size_t size);

class BGSMusicType final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 102;
    BGSMusicType() noexcept { set_form_type(kFormType); }
    explicit BGSMusicType(MusicTypeFields fields);
    ~BGSMusicType() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& sound_file() const noexcept { return soundFile_; }
    // ANAM. The reference constructor (0x00591200) copies runtimeFloatSettingDefault313; a fresh form stores 0.0f,
    // which is neither looping nor attenuated.
    float attenuation() const noexcept { return attenuation_; }
    // BGSMusicType::GetLooping (0x00830050): positive attenuation means "loop".
    bool looping() const noexcept { return attenuation_ > 0.0f; }

private:
    std::string editorId_;
    std::string soundFile_;
    float attenuation_ = 0.0f;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_music_type_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 102 with the factory. Safe to call more than once.
void register_music_type_form();
