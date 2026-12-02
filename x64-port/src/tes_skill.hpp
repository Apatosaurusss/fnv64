#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, the shared 12-byte OBND shape

// TESSkill (SKIL, form type 15).
//
// Reference shape: TESForm + TESDescription (+0x18) + TESTexture (+0x20), 0x60 bytes. The skill tail starts at +0x2c:
//
//   +0x2c SkillData m_kData (0x14)
//           +0  i32 skill            saved as INDX by SaveForm
//           +4  i32 attribute        Oblivion attribute index 0..7
//           +8  i32 specialization   0 combat, 1 magic, 2 stealth
//           +12 f32 useValueFirst
//           +16 f32 useValueSecond
//   +0x40 TESDescription[4]          ANAM, JNAM, ENAM, MNAM (Apprentice..Master text)
//
// The reference switch of tesskill.cpp (TESSkill::LoadForm, 0x00618130):
//
//   EDID 0x44494445  editor ID; TESFile::GetChunkData(buffer, 0x200), so the buffer is 512 bytes
//   OBND 0x444e424f  TESForm::readOBNDSubRecord -> TESBoundObject::LoadBoundData (0x0050e810), 12 bytes
//   DESC 0x43534544  TESDescription::ReadDescriptionFromFile (0x00482d50) on +0x18
//   ICON 0x4e4f4349  TESTexture::ReadTextureData (0x0048e3d0) on +0x20; one leading '\' is stripped
//   DATA 0x41544144  ReadTypedData(+0x2c, 0x14), exactly 20 bytes; all five words are endian-swapped
//   ANAM 0x4d414e41  TESDescription::ReadDescriptionFromFile on +0x40
//   JNAM 0x4d414e4a  TESDescription::ReadDescriptionFromFile on +0x48
//   ENAM 0x4d414e45  TESDescription::ReadDescriptionFromFile on +0x50
//   MNAM 0x4d414e4d  TESDescription::ReadDescriptionFromFile on +0x58
//
// Load has no default case. INDX (0x58444e49) is not one of its cases even though SaveForm (0x00617fc0) writes it
// from SkillData::skill, so an INDX in a plugin record is ignored here too. Fallout 3/Fallout: New Vegas master files
// contain no SKIL records (skills are AVIF), but the engine factory and this loader are still present for the type.
//
// InitializeComponent/ResetData (0x00617ea0) seeds SkillData with skill -1, attribute 5, specialization 0 and both use
// values 1.0. Those values survive a record with no DATA chunk; a short DATA chunk overwrites the buffer from zero
// instead (TESFile::GetChunkData copies what is present into a zeroed destination). An oversized fixed chunk copies
// width-1 bytes and NULs the last byte. A truncated subrecord header or a declared size past the payload is a framing
// error and rejects the record.
//
// TESDescription keeps a plugin-file offset, not the text. Because this payload decoder has no owning TESFile cursor,
// it records DESC presence and keeps the chunk bytes for ANAM/JNAM/ENAM/MNAM and DESC alike.

// The 20-byte DATA block. The reference calls it SKILL_DATA and endian-swaps all five 32-bit words.
struct SkillData
{
    static constexpr std::int32_t kNoSkill = -1;
    static constexpr std::int32_t kDefaultAttribute = 5;   // Endurance
    static constexpr std::int32_t kDefaultSpecialization = 0;   // Combat

    std::int32_t skill = kNoSkill;                            // +0, the INDX value; -1 means none
    std::int32_t attribute = kDefaultAttribute;               // +4
    std::int32_t specialization = kDefaultSpecialization;     // +8
    float useValueFirst = 1.0f;                               // +12
    float useValueSecond = 1.0f;                              // +16
};

static_assert(sizeof(SkillData) == 20, "SKIL DATA is twenty serialized bytes");

// What a SKIL record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form.
struct SkillFields
{
    static constexpr std::size_t kEditorIdBytes = 512;   // GetChunkData(buffer, 0x200)
    static constexpr std::size_t kBoundDataBytes = 12;   // OBND
    static constexpr std::size_t kDataBytes = 20;        // DATA
    static constexpr std::size_t kRankDescriptionCount = 4;   // ANAM, JNAM, ENAM, MNAM

    std::string editorId;                                 // EDID
    BoundVolume bounds;                                   // OBND
    bool hasDescription = false;                          // DESC was present
    std::string description;                              // DESC chunk bytes, not an inline engine string
    std::string icon;                                     // ICON, one leading '\' stripped
    SkillData data;                                       // DATA, constructor defaults when absent
    std::array<std::string, kRankDescriptionCount> rankDescriptions{};   // ANAM, JNAM, ENAM, MNAM
    std::string error;
};

// Decodes the nine switch cases above. Unknown tags are ignored, as Load has no default case.
SkillFields decode_skill(const std::uint8_t* payload, std::size_t size);

class TESSkill final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 15;
    static constexpr std::size_t kDataBytes = SkillFields::kDataBytes;
    static constexpr std::size_t kRankDescriptionCount = SkillFields::kRankDescriptionCount;

    TESSkill() noexcept { set_form_type(kFormType); }
    explicit TESSkill(SkillFields fields);
    ~TESSkill() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    bool has_description() const noexcept { return hasDescription_; }
    const std::string& description() const noexcept { return description_; }
    const std::string& icon() const noexcept { return icon_; }

    const SkillData& data() const noexcept { return data_; }
    SkillData& data() noexcept { return data_; }
    std::int32_t skill() const noexcept { return data_.skill; }
    std::int32_t attribute() const noexcept { return data_.attribute; }
    std::int32_t specialization() const noexcept { return data_.specialization; }
    float use_value_first() const noexcept { return data_.useValueFirst; }
    float use_value_second() const noexcept { return data_.useValueSecond; }

    // 0 ANAM apprentice, 1 JNAM journeyman, 2 ENAM expert, 3 MNAM master.
    const std::array<std::string, kRankDescriptionCount>& rank_descriptions() const noexcept
    {
        return rankDescriptions_;
    }
    const std::string& rank_description(std::size_t rank) const noexcept
    {
        return rank < rankDescriptions_.size() ? rankDescriptions_[rank] : emptyString();
    }
    const std::string& apprentice_text() const noexcept { return rankDescriptions_[0]; }
    const std::string& journeyman_text() const noexcept { return rankDescriptions_[1]; }
    const std::string& expert_text() const noexcept { return rankDescriptions_[2]; }
    const std::string& master_text() const noexcept { return rankDescriptions_[3]; }

private:
    static const std::string& emptyString() noexcept;

    std::string editorId_;
    BoundVolume bounds_;
    bool hasDescription_ = false;
    std::string description_;
    std::string icon_;
    SkillData data_;
    std::array<std::string, kRankDescriptionCount> rankDescriptions_{};
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_skill_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 15 with the factory. register_builtin_forms lives in tes_object_stat.cpp, so the aggregate table
// needs a separate call to this function.
void register_skill_form();
