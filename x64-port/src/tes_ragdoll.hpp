#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

// BGSRagdoll (RAGD, form type 99 = 0x63), the ragdoll/IK/pose-matching description referenced by BPTD's RAGA and by
// actors.
//
// Reference shape: TESForm +0x00, TESModel +0x18, SaveMetadata SaveStruct +0x30, RagdollAnimationData FeedbackData
// +0x40, FootIK_DATA FootIKData +0x90, LookIK_DATA LookIKData +0xd0, GrabIK_DATA GrabIKData +0xf4,
// RagdollFeedbackProfile PoseMatchingData +0x118, int iSkeletonID +0x13c, BGSBodyPartData* pBodyPartData +0x140 and
// TESActorBase* pPreviewActor +0x144; the reference asserts 0x148. The port keeps the values a plugin record supplies
// and lets the compiler choose the size.
//
// Entry points: constructor 0x005ed680, ResetFormData 0x005edd00, LoadForm/Load 0x005ee640, InitItem 0x005eea20,
// Save 0x005ee110, Copy 0x005eeb70, Compare 0x005eec60, ClearData 0x005edfb0 and the destructor 0x005edc30. The nested
// constructors are RagdollFeedbackData 0x005ed760, its system block 0x005ed790, FootIK_DATA 0x005ed850,
// LookIK_DATA 0x005ed910, GrabIK_DATA 0x005ed980, RagdollFeedbackProfile 0x005ed9f0 and InitDefaults 0x005eda60. The
// endian helpers are 0x005ee380 (RAFD), 0x005ee510 (DATA's four shorts) and 0x005ee580 (RAPS).
//
// Load rejects a form whose type is not 99 (0x63), then runs this switch with the exact reader widths:
//   EDID 0x44494445  editor ID; GetChunkData(editorID, 0x200). An oversized chunk is cut to 511 bytes plus a forced
//                    terminator; a shorter chunk is copied whole and ends at its first NUL.
//   OBND 0x444e424f  12-byte bound volume (readOBNDSubRecord); kept as BoundVolume even though the reference class
//                    itself has no TESBoundObject base.
//   MODL 0x4c444f4d  C-string model path (TESModel::LoadModelData).
//   MODT 0x54444f4d  TESModel::LoadModelData again, but MODT is the 24-byte-entry model texture list, not a path; it
//                    is dropped so it cannot overwrite MODL, as in the other model ports.
//   DATA 0x41544144  0x0e-byte SaveMetadata: four uint16 table counts (foot indices, leg, head, grab-arm), five
//                    enabled flags, then one padding byte.
//   XNAM 0x4d414e58  4-byte preview-actor FormID (pPreviewActor).
//   TNAM 0x4d414e54  4-byte body-part-data FormID (pBodyPartData).
//   RAFD 0x44464152  0x3c-byte RagdollFeedbackData::RagdollFeedbackSystemData: fifteen 32-bit words.
//   RAFB 0x42464152  the foot-index table: SaveMetadata::m_usFootIndexCount uint16 entries. Load copies count*2 bytes
//                    straight into RagdollAnimationData::m_kFootIndices, in file order.
//   RAPS 0x53504152  0x18-byte PoseMatching_DATA::PoseMatching_System_DATA.
//   ANAM 0x4d414e41  C-string pose-matching animation file (BSStringT::Set over the whole chunk).
//
// The leg, head and grab-arm tables whose sizes DATA declares are runtime-only: FootIK_DATA::FootIK_Leg_DATA,
// LookIK_DATA::LookIK_Head_DATA and GrabIK_DATA::GrabIK_Arm_DATA entries are built by the IK subsystem and never
// serialized. Only their counts survive a record; RAFB is the only table with entries in the file. iSkeletonID is also
// assigned at runtime, not loaded.
//
// Fixed-width chunks follow the engine's GetChunkData: a short chunk keeps its leading bytes and zero-fills the rest,
// and a longer chunk contributes its leading bytes. A missing fixed chunk keeps the ResetFormData / constructor
// defaults (feedback 0.8/0.17/..., pose matching -1,-1,-1,...). Broken subrecord framing is an error rather than a
// partial record. Unknown tags are skipped, as the reference switch has no default case.

// DATA, 0x0e bytes, the packed SaveMetadata image. The four counts size the ragdoll's tables; the five bytes after
// them are the RagdollAnimationData/FootIK/LookIK/GrabIK/PoseMatching enabled flags in the same order Load assigns
// them.
struct RagdollSaveData
{
    static constexpr std::size_t kSize = 0x0e;

    std::uint16_t footIndexCount = 0;            // +0x00 m_usFootIndexCount
    std::uint16_t legDataCount = 0;              // +0x02 m_usLegDataCount
    std::uint16_t headDataCount = 0;             // +0x04 m_usHeadDataCount
    std::uint16_t grabArmDataCount = 0;          // +0x06 m_usGrabArmDataCount
    bool ragdollAnimationEnabled = false;        // +0x08 m_bRagdollAnimationEnabled
    bool footIkEnabled = false;                  // +0x09 m_bFootIKEnabled
    bool lookIkEnabled = false;                  // +0x0a m_bLookIKEnabled
    bool grabIkEnabled = false;                  // +0x0b m_bGrabIKEnabled
    bool ragdollFeedbackEnabled = false;         // +0x0c m_bRagdollFeedbackEnabled
    std::uint8_t padding = 0;                    // +0x0d layoutPaddingD
};

static_assert(sizeof(RagdollSaveData) == RagdollSaveData::kSize, "RAGD DATA must stay 0x0e bytes");
static_assert(offsetof(RagdollSaveData, legDataCount) == 0x02, "RAGD leg count offset");
static_assert(offsetof(RagdollSaveData, headDataCount) == 0x04, "RAGD head count offset");
static_assert(offsetof(RagdollSaveData, grabArmDataCount) == 0x06, "RAGD grab-arm count offset");
static_assert(offsetof(RagdollSaveData, ragdollFeedbackEnabled) == 0x0c, "RAGD feedback flag offset");
static_assert(offsetof(RagdollSaveData, padding) == 0x0d, "RAGD DATA padding offset");

// RAFD, 0x3c bytes: RagdollFeedbackData::RagdollFeedbackSystemData, thirteen floats and two raw 32-bit words. The
// defaults are the values BGSRagdoll::ResetFormData writes; the last two words are never touched by ResetFormData and
// keep the RagdollFeedbackSystemData constructor's 10000/30000.
struct RagdollFeedbackData
{
    static constexpr std::size_t kSize = 0x3c;

    float feedbackParameter1 = 0.8f;             // +0x00 m_fFeedbackParameter1
    float heirGain = 0.17f;                      // +0x04 fHeirGain
    float feedbackParameter3 = 0.05f;            // +0x08 m_fFeedbackParameter3
    float velGain = 0.6f;                        // +0x0c fVelGain
    float feedbackParameter5 = 1.0f;             // +0x10 m_fFeedbackParameter5
    float snapGain = 0.1f;                       // +0x14 fSnapGain
    float feedbackParameter7 = 0.0f;             // +0x18 m_fFeedbackParameter7
    float feedbackParameter8 = 3.0f;             // +0x1c m_fFeedbackParameter8
    float feedbackParameter9 = 0.3f;             // +0x20 m_fFeedbackParameter9
    float feedbackParameter10 = 0.3f;            // +0x24 m_fFeedbackParameter10
    float feedbackParameter11 = 3.0f;            // +0x28 m_fFeedbackParameter11
    float feedbackParameter12 = 14.0f;           // +0x2c m_fFeedbackParameter12
    float feedbackParameter13 = 18.0f;           // +0x30 m_fFeedbackParameter13
    std::uint32_t threeFloatsAndTwoIntegers = 10000;   // +0x34 raw word
    std::uint32_t feedbackParameter14 = 30000;         // +0x38 m_uiFeedbackParameter14
};

static_assert(sizeof(RagdollFeedbackData) == RagdollFeedbackData::kSize, "RAFD must stay 0x3c bytes");
static_assert(offsetof(RagdollFeedbackData, velGain) == 0x0c, "RAFD velocity gain offset");
static_assert(offsetof(RagdollFeedbackData, feedbackParameter13) == 0x30, "RAFD parameter 13 offset");
static_assert(offsetof(RagdollFeedbackData, feedbackParameter14) == 0x38, "RAFD parameter 14 offset");

// RAPS, 0x18 bytes: PoseMatching_DATA::PoseMatching_System_DATA, three int16 indices, one bool, a padding byte and four
// floats. The defaults are InitDefaults' -1,-1,-1 / 0 / 0,0,0.1,0 (RagdollFeedbackProfile's constructor).
struct RagdollPoseMatching
{
    static constexpr std::size_t kSize = 0x18;

    std::int16_t firstRagdollFeedbackIndex = -1;     // +0x00
    std::int16_t secondRagdollFeedbackIndex = -1;    // +0x02
    std::int16_t thirdRagdollFeedbackIndex = -1;     // +0x04
    bool shortTripleFloatPairRecord = false;         // +0x06
    std::uint8_t padding = 0;                        // +0x07 layoutPadding7
    float shortFlagFloatRecord = 0.0f;               // +0x08
    float fourFloatRecord = 0.0f;                    // +0x0c
    float fourFloatParameterBlock = 0.1f;            // +0x10
    float fourthParameter = 0.0f;                    // +0x14
};

static_assert(sizeof(RagdollPoseMatching) == RagdollPoseMatching::kSize, "RAPS must stay 0x18 bytes");
static_assert(offsetof(RagdollPoseMatching, shortTripleFloatPairRecord) == 0x06, "RAPS bool offset");
static_assert(offsetof(RagdollPoseMatching, shortFlagFloatRecord) == 0x08, "RAPS first float offset");
static_assert(offsetof(RagdollPoseMatching, fourthParameter) == 0x14, "RAPS fourth float offset");

// What a RAGD record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is how the bulk path counts failures.
struct RagdollFields
{
    std::string editorId;                    // EDID
    std::string model;                       // MODL only; MODT is model data, not a path
    BoundVolume bounds;                      // OBND
    RagdollSaveData saveData;                // DATA 0x0e
    bool hasSaveData = false;                // true once a DATA subrecord was decoded
    FormId previewActor = 0;                 // XNAM
    FormId bodyPartData = 0;                 // TNAM
    RagdollFeedbackData feedback;            // RAFD 0x3c; ResetFormData defaults until RAFD replaces them
    bool hasFeedback = false;                // true once RAFD was decoded
    std::vector<std::uint16_t> footIndices;  // RAFB, footIndexCount entries in file order
    RagdollPoseMatching poseMatching;        // RAPS 0x18; InitDefaults until RAPS replaces them
    bool hasPoseMatching = false;            // true once RAPS was decoded
    std::string animationFile;               // ANAM
    std::string error;
};

// Load's switch: EDID, OBND, MODL, DATA, XNAM, TNAM, RAFD, RAFB, RAPS and ANAM. Unknown tags are ignored, as the
// reference switch has no default case. Short fixed chunks zero-fill; a longer one contributes its leading bytes.
// RAFB is sized from the record's DATA count (the last DATA chunk wins) and zero-fills a short chunk, so tag order in
// the record does not change the result.
RagdollFields decode_ragdoll(const std::uint8_t* payload, std::size_t size);

class BGSRagdoll final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 99;

    // Serialized widths of the fixed-size members.
    static constexpr std::size_t kEditorIdBytes = 0x200;      // GetChunkData(editorID, 0x200)
    static constexpr std::size_t kBoundDataBytes = 12;        // OBND
    static constexpr std::size_t kDataBytes = RagdollSaveData::kSize;        // DATA
    static constexpr std::size_t kLinkBytes = 4;              // XNAM / TNAM
    static constexpr std::size_t kFeedbackBytes = RagdollFeedbackData::kSize; // RAFD
    static constexpr std::size_t kFootIndexBytes = 2;         // RAFB entry
    static constexpr std::size_t kPoseMatchingBytes = RagdollPoseMatching::kSize; // RAPS

    BGSRagdoll() noexcept { set_form_type(kFormType); }
    explicit BGSRagdoll(RagdollFields fields);
    ~BGSRagdoll() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const RagdollSaveData& save_data() const noexcept { return saveData_; }
    bool has_save_data() const noexcept { return hasSaveData_; }
    FormId preview_actor() const noexcept { return previewActor_; }
    FormId body_part_data() const noexcept { return bodyPartData_; }
    const RagdollFeedbackData& feedback() const noexcept { return feedback_; }
    bool has_feedback() const noexcept { return hasFeedback_; }
    const std::vector<std::uint16_t>& foot_indices() const noexcept { return footIndices_; }
    const RagdollPoseMatching& pose_matching() const noexcept { return poseMatching_; }
    bool has_pose_matching() const noexcept { return hasPoseMatching_; }
    const std::string& animation_file() const noexcept { return animationFile_; }

    // The four DATA counts, exposed directly because the leg/head/grab tables themselves are runtime-only.
    std::uint16_t foot_index_count() const noexcept { return saveData_.footIndexCount; }
    std::uint16_t leg_data_count() const noexcept { return saveData_.legDataCount; }
    std::uint16_t head_data_count() const noexcept { return saveData_.headDataCount; }
    std::uint16_t grab_arm_data_count() const noexcept { return saveData_.grabArmDataCount; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    RagdollSaveData saveData_;
    bool hasSaveData_ = false;
    FormId previewActor_ = 0;
    FormId bodyPartData_ = 0;
    RagdollFeedbackData feedback_;
    bool hasFeedback_ = false;
    std::vector<std::uint16_t> footIndices_;
    RagdollPoseMatching poseMatching_;
    bool hasPoseMatching_ = false;
    std::string animationFile_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_ragdoll_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 99 with the factory. A second registration is refused by register_form_constructor.
void register_ragdoll_form();
