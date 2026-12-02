#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// MediaSet (record signature MSET, form type 111 = 0x6f).
//
// Reference shape (include/MediaSet.h, reference size 0xc4): TESForm + TESFullName, then the media
// type, six media-layer entries, an enable-flag byte, four floats and two sound pointers:
//
//   +0x24 unsigned int uiMinLayerUpdate   runtime only, not a record tag
//   +0x28 unsigned int uiSeekTime         runtime only, not a record tag
//   +0x2c unsigned int uiLoopUpdate       runtime only, not a record tag
//   +0x30 bool bStarted                   runtime only
//   +0x31 bool bInCombat                  runtime only
//   +0x32 bool bInTension                 runtime only
//   +0x33 bool bIsDay                     runtime only
//   +0x34 char cCurrentLayer              runtime only
//   +0x38 TESFullName MediaSetName        FULL
//   +0x44 MEDIASETTYPE Type               NAM1
//   +0x48 MediaSetEntry pMLOne ... pMLSix the six layers (0x10 bytes each in the reference)
//   +0xa8 char cEnableFlags               PNAM
//   +0xac float fOne                      DNAM
//   +0xb0 float fTwo                      ENAM
//   +0xb4 float fThree                    FNAM
//   +0xb8 float fFour                     GNAM
//   +0xbc TESSound* pSoundOne             HNAM
//   +0xc0 TESSound* pSoundTwo             INAM
//
// A MediaSetEntry owns a BSStringT name, a float attenuation and a float percent. The port keeps those
// three record-owned values per layer and stores the two sound links as 32-bit FormIDs; it never carries
// the x86 pointers or the runtime playback state.
//
// Entry points: MediaSet::MediaSet 0x00597610, ~MediaSet 0x005978b0, InitItem 0x00598a70,
// ClearData 0x00599bd0, InitializeData/ResetFormData 0x00599b30, Load 0x00598bc0, Save 0x005991b0,
// Copy 0x00599550, Compare 0x005997c0, Update 0x00597990, UpdateLayerLocation 0x00597a60,
// PointLocation 0x00598060, UpdateBattle 0x00598550 and UpdateIncidentals 0x00598890.
// MediaSetEntry::Reset is 0x00597850; the entry constructor is 0x005977d0, its copy constructor
// 0x00599780, MediaLayer::Copy 0x00599700 and MediaLayer::Compare 0x00599a50.
//
// MediaSet::Load's switch, with the tag as it appears in the file. The decompiled case labels are the
// same four characters in reverse order because the reference reads the fourcc as a little-endian int:
//
//   EDID  editor id. Variable width; SetEditorID_AtRuntime receives a C string.
//   OBND  readOBNDSubRecord. MediaSet has no bound-data component of its own, so the 12 bytes go
//         nowhere; the tag is accepted and dropped.
//   FULL  TESFullName::LoadFullNameChunk. Variable width; the full name string.
//   NAM1  exactly 4 bytes, the MEDIASETTYPE dword.
//   NAM2  variable C string, layer 1 name
//   NAM3  variable C string, layer 2 name
//   NAM4  variable C string, layer 3 name
//   NAM5  variable C string, layer 4 name
//   NAM6  variable C string, layer 5 name
//   NAM7  variable C string, layer 6 name
//         Each non-empty name is stored with the literal prefix "Data\Music\" prepended by Load.
//   NAM8  exactly 4 bytes, float attenuation, layer 1
//   NAM9  exactly 4 bytes, float attenuation, layer 2
//   NAM0  exactly 4 bytes, float attenuation, layer 3
//   ANAM  exactly 4 bytes, float attenuation, layer 4
//   BNAM  exactly 4 bytes, float attenuation, layer 5
//   CNAM  exactly 4 bytes, float attenuation, layer 6
//   JNAM  exactly 4 bytes, float percent, layer 1
//   KNAM  exactly 4 bytes, float percent, layer 2
//   LNAM  exactly 4 bytes, float percent, layer 3
//   MNAM  exactly 4 bytes, float percent, layer 4
//   NNAM  exactly 4 bytes, float percent, layer 5
//   ONAM  exactly 4 bytes, float percent, layer 6
//   PNAM  exactly 1 byte, cEnableFlags
//   DNAM  exactly 4 bytes, float fOne
//   ENAM  exactly 4 bytes, float fTwo
//   FNAM  exactly 4 bytes, float fThree
//   GNAM  exactly 4 bytes, float fFour
//   HNAM  exactly 4 bytes, sound link for pSoundOne
//   INAM  exactly 4 bytes, sound link for pSoundTwo
//
// The switch has no default case, so every other tag is skipped. There is no DATA case: retail MSET
// records finish with a zero-length DATA chunk, which Load ignores like any unknown tag. There is no
// fixed settings block to decode, and this reader does not invent one.
//
// HNAM and INAM are the record's repeated sound-link entries. Load handles both in one shared body and
// stores HNAM in pSoundOne and INAM in pSoundTwo; retail records write HNAM before INAM. The port keeps
// the same two-slot order, so a consumer can iterate the links without consulting the tag that supplied
// them. A later duplicate of either tag replaces the earlier link, as the reference case does.
//
// The reference constructor sets Type to (MEDIASETTYPE)-1 and calls MediaSetEntry::Reset on all six
// layers: name cleared, attenuation = runtimeFloatSettingDefault313, percent = 100.0f. That setting's
// value is not recovered, so the port's default attenuation is 0.0f. the
// other ported record defaults.

// MEDIASETTYPE (include/MediaSet.h). Unset is the constructor's -1, not a record value.
enum class MediaSetType : std::int32_t
{
    Unset = -1,
    Battle = 0,
    LayerLocation = 1,
    LayerDungeon = 2,
    Incidental = 3,
};

static_assert(sizeof(MediaSetType) == 4, "NAM1 is a 32-bit dword");

inline constexpr std::size_t kMediaSetLayerCount = 6;

// One MediaSetEntry: what NAM2/NAM8/JNAM supply for layer 1, and likewise for the other five layers.
struct MediaSetLayer
{
    std::string name;                  // NAM2..NAM7, with "Data\Music\" prepended by Load
    float attenuation = 0.0f;          // NAM8/NAM9/NAM0/ANAM/BNAM/CNAM (Reset uses an unrecovered runtime setting)
    float percent = 100.0f;            // JNAM/KNAM/LNAM/MNAM/NNAM/ONAM (MediaSetEntry::Reset)
};

// What an MSET record supplies. Kept separate from the object so the record can be decoded and checked
// without constructing a form, which is also how the bulk path counts failures.
struct MediaSetFields
{
    std::string editorId;              // EDID
    std::string fullName;              // FULL
    MediaSetType type = MediaSetType::Unset; // NAM1
    // Layer order is the reference's pMLOne..pMLSix order, not the tag order: NAM8 before NAM9 before
    // NAM0 before ANAM, and JNAM..ONAM in the same six slots.
    std::array<MediaSetLayer, kMediaSetLayerCount> layers{};
    std::uint8_t enableFlags = 0;      // PNAM
    float floatOne = 0.0f;             // DNAM
    float floatTwo = 0.0f;             // ENAM
    float floatThree = 0.0f;           // FNAM
    float floatFour = 0.0f;            // GNAM
    // HNAM fills slot 0 (pSoundOne), INAM slot 1 (pSoundTwo). Retail writes them in that order.
    std::array<FormId, 2> sounds{};
    std::string error;
};

// Decodes EDID, OBND (dropped), FULL, NAM1, NAM2..NAM7, NAM8..NAM0, ANAM..CNAM, JNAM..ONAM, PNAM,
// DNAM..GNAM and HNAM/INAM. Unknown tags are ignored, as the reference switch has no default case.
// Fixed-width reads are copied into zeroed words, so a short chunk zero-fills the bytes it does not
// supply; broken subrecord framing (a declared length that runs past the payload) is an error.
MediaSetFields decode_media_set(const std::uint8_t* payload, std::size_t size);

class MediaSet final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 111;
    static constexpr std::size_t kLayerCount = kMediaSetLayerCount;

    MediaSet() noexcept { set_form_type(kFormType); }
    explicit MediaSet(MediaSetFields fields);
    ~MediaSet() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    MediaSetType type() const noexcept { return type_; }
    const std::array<MediaSetLayer, kLayerCount>& layers() const noexcept { return layers_; }
    const MediaSetLayer& layer(std::size_t index) const noexcept { return layers_[index]; }
    std::uint8_t enable_flags() const noexcept { return enableFlags_; }
    float float_one() const noexcept { return floatOne_; }
    float float_two() const noexcept { return floatTwo_; }
    float float_three() const noexcept { return floatThree_; }
    float float_four() const noexcept { return floatFour_; }
    FormId sound_one() const noexcept { return sounds_[0]; }
    FormId sound_two() const noexcept { return sounds_[1]; }
    const std::array<FormId, 2>& sounds() const noexcept { return sounds_; }

private:
    std::string editorId_;
    std::string fullName_;
    MediaSetType type_ = MediaSetType::Unset;
    std::array<MediaSetLayer, kLayerCount> layers_{};
    std::uint8_t enableFlags_ = 0;
    float floatOne_ = 0.0f;
    float floatTwo_ = 0.0f;
    float floatThree_ = 0.0f;
    float floatFour_ = 0.0f;
    std::array<FormId, 2> sounds_{};
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_media_set_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 111 with the factory. Safe to call more than once; register_form_constructor refuses
// a duplicate.
void register_media_set_form();
