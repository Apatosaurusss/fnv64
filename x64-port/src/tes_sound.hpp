#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI

// TESSound (form type 13, record tag SOUN).
//
// Reference shape (include/TESSound.h, reference size 0x6c): TESBoundAnimObject, TESSoundFile, then the 0x25-byte
// sound-data block at +0x44 (a TESSound__SOUND_DATA plus three bytes of tail padding, so the enclosing class ends at
// 0x6c). The port keeps the editor ID, the sound path, the bound volume and the sound data, and lets the compiler
// choose the class size.
//
// TESSound::TESSound is 0x005e2b70, ResetFormData 0x005e2ef0, Load 0x005e3160 and GenerateDefaultObjects 0x005e3600.
// The constructor calls ResetFormData, so the defaults below are what an untouched record holds.

// The sound data block. Layout of TESSound__SOUND_DATA (0x25 bytes of fields, sizeof 0x28 with alignment):
//   0x00 uint8  minAttenuation          (SNDX iMin)
//   0x01 uint8  maxAttenuation          (SNDX iMax)
//   0x02 int8   frequencyAdjustment     (SNDX m_cPitchAdjustment, a pitch shift in percent)
//   0x03 uint8  unused                  (unk03; SNDX m_ucUnused is not copied by Load)
//   0x04 uint32 flags                   (SNDX iFlags)
//   0x08 uint16 staticAttenuation       (SNDX m_uiFrequency despite the name)
//   0x0a uint16 stopTime                (SNDX m_aucAttenuationBytes)
//   0x0c uint16 attenuationCurve[5]     (ANAM)
//   0x16 uint16 reverbAttenuation       (GNAM)
//   0x18 uint32 priority                (unk18; HNAM; ResetFormData sets 128)
//   0x1c uint32 unknown1c               (no tag writes it)
//   0x20 uint32 unknown20               (no tag writes it)
//   0x24 int8   frequencyVariance       (the RNAM sound-flag byte aliases this: RNAM is one byte at +0x24)
//
// There are no "sound type", min/max distance or static/dynamic channel members in the Fallout: New Vegas SOUN layout;
// the only classification word is `flags`, and distance is expressed by the attenuation curve.
struct SoundData
{
    std::uint8_t minAttenuation = 0;       // +0x00
    std::uint8_t maxAttenuation = 0;       // +0x01
    std::int8_t frequencyAdjustment = 0;   // +0x02
    std::uint8_t unused = 0;               // +0x03
    std::uint32_t soundFlags = 0;          // +0x04
    std::uint16_t staticAttenuation = 0;   // +0x08
    std::uint16_t stopTime = 0;            // +0x0a
    std::uint16_t attenuationCurve[5] = {100, 50, 20, 5, 0};   // +0x0c
    std::uint16_t reverbAttenuation = 80;  // +0x16
    std::uint32_t priority = 128;          // +0x18, unk18
    std::uint32_t unknown1c = 0;           // +0x1c
    std::uint32_t unknown20 = 0;           // +0x20
    std::int8_t frequencyVariance = 0;     // +0x24, also the RNAM sound flag
};

static_assert(sizeof(SoundData) == 40, "SOUND_DATA is 0x25 bytes of fields, padded to 0x28");
static_assert(offsetof(SoundData, frequencyVariance) == 0x24, "RNAM aliases the trailing byte");

// What a SOUN record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct SoundFields
{
    std::string editorId;   // EDID
    std::string soundFile;  // FNAM, the .wav path (TESSoundFile::SetSoundFile)
    BoundVolume bounds;     // OBND, read by TESBoundAnimObject::readOBNDSubRecord
    SoundData data;         // SNDD, or the legacy SNDX plus ANAM/GNAM/HNAM/RNAM
    std::string error;
};

// TESSound::Load's switch: EDID, OBND, FNAM, RNAM, SNDD, SNDX, ANAM, GNAM, HNAM. Unknown tags are ignored, as the
// reference has no default case. The fixed-size chunks are errors when shorter than their reader, not defaults:
// FNAM/EDID are strings, OBND is 12 bytes, SNDD is the 36-byte prefix (0x24, everything before frequencyVariance),
// SNDX is the 12-byte legacy header, ANAM is 10 bytes, GNAM 2, HNAM 4 and RNAM 1.
SoundFields decode_sound(const std::uint8_t* payload, std::size_t size);

class TESSound : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 13;
    TESSound() noexcept { set_form_type(kFormType); }
    explicit TESSound(SoundFields fields);
    ~TESSound() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& sound_file() const noexcept { return soundFile_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const SoundData& data() const noexcept { return data_; }
    // RNAM's one byte and data.frequencyVariance are the same byte in the reference layout.
    std::int8_t sound_flag() const noexcept { return data_.frequencyVariance; }

private:
    std::string editorId_;
    std::string soundFile_;
    BoundVolume bounds_;
    SoundData data_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_sound_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 13 with the factory. Safe to call more than once, but register_form_constructor refuses a duplicate.
void register_sound_form();
