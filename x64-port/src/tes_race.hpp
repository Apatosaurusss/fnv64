#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESRace (RACE, form type 12; the factory table records 0x524 bytes). Constructor 0x00610210,
// InitializeData/ResetFormData 0x006106a0, Load 0x00610cd0, destructor 0x006104c0.
//
// This data class ports the identity half of TESRace::Load: EDID, FULL, DATA, VTCK, DNAM, the HNAM/ENAM
// link lists, and the index-0 model path of each sex. Everything the loader writes into the
// m_kBodyPartModels[2][8] / m_kHeadPartModels[2][3] / m_kBodyPartTextures / m_kHeadPartTextures arrays and
// the FaceGen matrices is dropped; those arrays are not reproduced.
//
// DATA is the 36-byte RaceDefinitionData (include/RaceDefinitionData.h; fopdoc FalloutNV/RACE):
//   +0x00  7 x {int8 skill, int8 bonus}   skill bonuses
//   +0x0e  byte[2]                        unused padding
//   +0x10  float                          male height
//   +0x14  float                          female height
//   +0x18  float                          male weight
//   +0x1c  float                          female weight
//   +0x20  uint32                         flags (1 Playable, 4 Child)
// All four floats are 32-bit. ResetFormData zeroes the block, sets every skill byte to -1 and both heights
// and both weights to 1.0, which are the defaults below.
//
// Model paths. FNV reuses INDX and the MNAM/FNAM gender markers twice: NAM0 opens the head section (eight
// indices, 0 = Head) and NAM1 opens the body section (three model indices, 0 = Upper Body). A MODL chunk
// then sets the path of the current part. Only part 0 is kept, so the fields below are the male/female head
// model and the male/female body (Upper Body) model. MODT/MODD/MOSD update their TESModel but carry no
// path, and every other part is dropped with the arrays.
//
// Link tags:
//   VTCK 8       two FormIDs: male voice, female voice (A 4-byte chunk makes the reference re-seat the
//                engine's global default voice types without reading it; the port leaves the 0 default.)
//   DNAM 8       two FormIDs: male default hair style, female default hair style
//   HNAM 4 x n   hair FormIDs, record order; the reference ignores a chunk whose size is not a multiple of 4
//   ENAM 4 x n   eye FormIDs, record order; same size rule
// The reference resolves these through the form table and drops unresolvable IDs; a data class has no form
// table, so the raw FormIDs are kept. ResetFormData leaves DNAM at null and points VTCK at the engine's
// global default male/female voice types; 0 is the port's spelling of "no explicit plugin voice".
//
// Skipped tags from the same switch: OBND, DESC, SPEL, XNAM, ONAM, YNAM, CNAM (default hair colours),
// PNAM/UNAM (FaceGen clamps), ATTR (attributes), FGGS/FGGA/FGTS (FaceGen matrices), SNAM (race attribute),
// NAM2 (part-tracking flag), ICON/MICO, the per-part texture/model chunks, and every INDX/MODL beyond part 0.
// Unknown tags are ignored, as the reference switch has no default case for them. A fixed-size chunk shorter
// than its reader (DATA 36, DNAM 8, INDX 4) is an error rather than a default.

inline constexpr std::size_t kRaceDataBytes = 36;

// WeaponSkillEntry: one signed skill index and its signed bonus.
struct RaceSkillBonus
{
    std::int8_t skill = -1;
    std::int8_t bonus = 0;
};

// RaceDefinitionData, decoded from the 36-byte DATA chunk.
struct RaceData
{
    static constexpr std::size_t kWireSize = kRaceDataBytes;

    std::array<RaceSkillBonus, 7> skillBonuses{};
    float maleHeight = 1.0f;   // +0x10
    float femaleHeight = 1.0f; // +0x14
    float maleWeight = 1.0f;   // +0x18
    float femaleWeight = 1.0f; // +0x1c
    std::uint32_t flags = 0;   // +0x20
};

static_assert(sizeof(RaceData) == RaceData::kWireSize, "DATA mirror is the 36-byte RaceDefinitionData");

// What a RACE record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct RaceFields
{
    std::string editorId;                  // EDID
    std::string fullName;                  // FULL
    RaceData data;                         // DATA
    FormId maleVoice = 0;                  // VTCK first word
    FormId femaleVoice = 0;                // VTCK second word
    FormId maleHairStyle = 0;              // DNAM first word
    FormId femaleHairStyle = 0;            // DNAM second word
    std::vector<FormId> hair;              // HNAM, record order
    std::vector<FormId> eyes;              // ENAM, record order
    std::string maleHeadModel;             // NAM0, MNAM, INDX 0, MODL
    std::string femaleHeadModel;           // NAM0, FNAM, INDX 0, MODL
    std::string maleBodyModel;             // NAM1, MNAM, INDX 0, MODL
    std::string femaleBodyModel;           // NAM1, FNAM, INDX 0, MODL
    std::string error;
};

// Decodes the fields above. See the tag table in the comment block for sizes and the dropped tags.
RaceFields decode_race(const std::uint8_t* payload, std::size_t size);

class TESRace final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 12;
    TESRace() noexcept { set_form_type(kFormType); }
    explicit TESRace(RaceFields fields);
    ~TESRace() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const RaceData& data() const noexcept { return data_; }
    FormId male_voice() const noexcept { return maleVoice_; }
    FormId female_voice() const noexcept { return femaleVoice_; }
    FormId male_hair_style() const noexcept { return maleHairStyle_; }
    FormId female_hair_style() const noexcept { return femaleHairStyle_; }
    const std::vector<FormId>& hair() const noexcept { return hair_; }
    const std::vector<FormId>& eyes() const noexcept { return eyes_; }
    const std::string& male_head_model() const noexcept { return maleHeadModel_; }
    const std::string& female_head_model() const noexcept { return femaleHeadModel_; }
    const std::string& male_body_model() const noexcept { return maleBodyModel_; }
    const std::string& female_body_model() const noexcept { return femaleBodyModel_; }

private:
    std::string editorId_;
    std::string fullName_;
    RaceData data_;
    FormId maleVoice_ = 0;
    FormId femaleVoice_ = 0;
    FormId maleHairStyle_ = 0;
    FormId femaleHairStyle_ = 0;
    std::vector<FormId> hair_;
    std::vector<FormId> eyes_;
    std::string maleHeadModel_;
    std::string femaleHeadModel_;
    std::string maleBodyModel_;
    std::string femaleBodyModel_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_race_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 12 with the factory. Safe to call more than once.
void register_race_form();
