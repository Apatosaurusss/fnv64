#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESReputation (REPU, form type 104 = 0x68).
//
// Reference shape (include/TESReputation.h): class size 0x50, bases TESForm, TESFullName, TESIcon and BGSMessageIcon,
// then ReputationLimitData data at +0x40, float fPositiveValue +0x44, float fNegativeValue +0x48 and ReputationType
// rSound +0x4c. The reference asserts sizeof(TESReputation) == 80, data at 64 and the two floats at 68 and 72.
//
// Addresses: TESReputation::TESReputation 0x006153c0 (ResetFormData, then SetFormType(0x68)), ResetFormData
// 0x00615560, Load 0x00616290, Save 0x00616470, destructor 0x006154b0, GetSaveSize 0x006165f0, SaveGame 0x00616660,
// LoadGame 0x006166a0, Compare 0x00616570, Copy 0x00616500.
//
// The retail Load switch (0x00616290) has exactly six cases:
//   EDID 0x44494445  C string; GetChunkData(alloca(chunkSize), 0x200)
//   OBND 0x444e424f  readOBNDSubRecord; 12 bytes. TESReputation is not a TESBoundObject and has no bound-data member,
//                    so the bytes are consumed and dropped.
//   FULL 0x4c4c5546  TESFullName::LoadFullNameChunk, C string
//   ICON 0x4e4f4349  TESTexture::ReadTextureData into the TESIcon base (+0x24), C string
//   MICO 0x4f43494d  BGSMessageIcon::LoadMessageIconChunk (+0x30), C string. The reference source spells the case
//                    'OCIM', which is the same dword as "MICO".
//   DATA 0x41544144  ReadTypedData(&data, sizeof(data)): one 4-byte float, ReputationLimitData::m_fMaximumReputation.
// There is no default case, so every other tag is skipped.
//
// ICON and MICO both go through TESTexture::ReadTextureData, which removes exactly one leading backslash before storing
// the path; the port reproduces that.
//
// fPositiveValue, fNegativeValue and rSound are not plugin chunks. LoadGame reads the two floats (four bytes each) and
// ResetFormData zeroes them; rSound is set only by the reputation-change helpers. They are runtime/save state and are
// therefore not part of this record decoder.
//
// Fixed chunks zero-fill when shorter than their reader, because GetChunkData copies only the bytes present into
// zero-initialised storage. DATA is the only fixed-width field with an observable value here (4 bytes), so a short
// DATA keeps its low bytes and zeroes the rest.

inline constexpr std::size_t kReputationEditorIdBytes = 0x200; // EDID GetChunkData cap
inline constexpr std::size_t kReputationBoundDataBytes = 12;  // OBND readOBNDSubRecord width
inline constexpr std::size_t kReputationDataBytes = 4;        // DATA, ReputationLimitData::m_fMaximumReputation

// What a REPU record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form.
struct ReputationFields
{
    std::string editorId;            // EDID
    std::string fullName;            // FULL
    std::string icon;                // ICON, TESIcon base (+0x24)
    std::string messageIcon;         // MICO, BGSMessageIcon base (+0x30)
    float maximumReputation = 0.0f;  // DATA, +0x40 (ReputationLimitData)
    std::string error;
};

// Decodes EDID, OBND, FULL, ICON, MICO and DATA. Unknown tags are ignored, as the reference switch has no default case.
// OBND is accepted at any length and dropped: there is no member to store it in. A short DATA chunk zero-fills; a
// longer one keeps its leading four bytes.
ReputationFields decode_reputation(const std::uint8_t* payload, std::size_t size);

class TESReputation final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 104;

    TESReputation() noexcept { set_form_type(kFormType); }
    explicit TESReputation(ReputationFields fields);
    ~TESReputation() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& icon() const noexcept { return icon_; }
    const std::string& message_icon() const noexcept { return messageIcon_; }
    float maximum_reputation() const noexcept { return maximumReputation_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::string icon_;
    std::string messageIcon_;
    float maximumReputation_ = 0.0f;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_reputation_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 104 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_reputation_form();
