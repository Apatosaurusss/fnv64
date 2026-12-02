#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESQuest (QUST, form type 71).
//
// Reference shape: TESForm + TESScriptableForm + TESIcon + TESFullName, QuestData data at +0x24,
// BSSimpleList<QuestStage*> m_kStageList at +0x44, BSSimpleList<BGSQuestObjective*> m_listObjectives at +0x4c,
// PerkEntryConditionSet at +0x54, ScriptLocals* at +0x5c, current stage mask at +0x60 and the runtime editor ID at
// +0x64; the reference asserts 0x6c. The port keeps the values a plugin record supplies and lets the compiler choose
// the size. FormIDs stay file-local, as in every other port decoder.
//
// Entry points: TESQuest::TESQuest 0x0060c4b0, ResetFormData 0x0060c740, Load 0x0060ceb0, Save 0x0060cd60,
// WriteToBuffer 0x0060e810. The nested loaders this class consumes are QuestStage::Load 0x0060f440,
// PlayerQuestData::Load 0x0060f6a0, RegionObjectEntry::Load 0x00610120 and BGSQuestObjective::Load 0x005ec370.
//
// Load's switch (no default case, so an unknown tag is skipped):
//   EDID 0x44494445  editor ID; the chunk is handed to a C-string consumer
//   OBND 0x444e424f  12-byte bound volume; dropped, a quest has no bound object in this port
//   SCRI 0x49524353  uint32 script FormID; dropped, the script form is not part of this data class
//   FULL 0x4c4c5546  display name; string
//   ICON 0x4e4f4349  icon path; dropped, TESIcon is not part of this data class
//   DATA 0x41544144  exactly 8 bytes: uint8 quest flags (m_ucEntryType), uint8 priority, 2 unused bytes,
//                    float quest delay time. Short chunks are malformed.
//   QOBJ 0x4a424f51  uint32 objective index; opens an objective. The nested loader then reads NNAM and returns.
//   NNAM 0x4d414e4e  objective display text; string, consumed by the open objective
//   QSTA 0x41545351  exactly 8 bytes: uint32 target reference FormID, uint32 done flag. Appends a target to the
//                    open objective (creating a default objective if QOBJ has not opened one) and closes the
//                    current stage/stage-item run.
//   INDX 0x58444e49  2 bytes: uint8 stage index, uint8 done flag. Load also accepts the legacy 8-byte variant and
//                    copies its first two bytes. Opens a stage.
//   QSDT 0x54445351  1 byte stage-item flags; opens a stage item under the current stage. Load assigns the item's
//                    index from a record-wide uint8 counter, then reads an immediately following NAM0.
//   NAM0 0x304d414e  4-byte next-quest FormID; belongs to the stage item opened by QSDT.
//   CNAM 0x4d414e43  0 bytes; marks the current stage item as having a log entry.
//   SCDA/SLSD/SCVR/SCRO/SCHR/SCRV  stage-item result-script payloads; dropped, the script form is not ported.
//   CTDA 0x41445443  28-byte TESConditionItem; dropped, condition sets are not decoded by this data class.
//
// The stage list and each stage's item list are ordered records, as Load appends them. The objective list and each
// objective's target list are likewise ordered. Load's item index counter is record-wide, so the second stage's first
// item continues the numbering rather than restarting at zero. No later-game fields (aliases, story manager, run
// once) exist here and none are modelled.
//
// The constructor's data defaults come from ResetFormData 0x0060c740: SetEnabled(true) sets bit 0x01, priority and
// delay time stay zero.

// The 8-byte QuestData block carried by DATA. The two padding bytes are not exposed.
struct QuestData
{
    static constexpr std::size_t kSerializedBytes = 8;
    static constexpr std::uint8_t kDefaultFlags = 0x01;

    std::uint8_t flags = kDefaultFlags;   // +0 m_ucEntryType
    std::uint8_t priority = 0;            // +1 ucPriority
    float delayTime = 0.0f;               // +4 fQuestDelayTime
};

// One QSDT stage item. The reference's script chunks and condition chunks are outside this data class.
struct QuestStageItem
{
    std::uint8_t index = 0;     // Load's record-wide item counter, written by SetIndex
    std::uint8_t flags = 0;     // QSDT +0
    FormId nextQuest = 0;       // NAM0
    bool hasLogEntry = false;   // CNAM
};

// One INDX stage and the QSDT items that follow it.
struct QuestStage
{
    std::uint8_t index = 0;     // INDX +0
    bool done = false;          // INDX +1
    std::vector<QuestStageItem> items;   // QSDT/NNAM/CNAM runs, in record order
};

// One QSTA target: RegionDataEntry's two words, stored in the target's reference slot and done flag.
struct QuestObjectiveTarget
{
    FormId reference = 0;       // QSTA +0; loaded into the target's reference slot
    std::uint32_t done = 0;     // QSTA +4
};

// One QOBJ objective and its NNAM text plus QSTA targets.
struct QuestObjective
{
    std::uint32_t index = 0;    // QOBJ
    std::string displayText;    // NNAM
    std::vector<QuestObjectiveTarget> targets;   // QSTA runs, in record order
};

// What a QUST record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct QuestFields
{
    static constexpr std::size_t kDataBytes = QuestData::kSerializedBytes;
    static constexpr std::size_t kStageHeaderBytes = 2;
    static constexpr std::size_t kLegacyStageBytes = 8;
    static constexpr std::size_t kStageItemBytes = 1;
    static constexpr std::size_t kNextQuestBytes = 4;
    static constexpr std::size_t kObjectiveHeaderBytes = 4;
    static constexpr std::size_t kTargetBytes = 8;

    std::string editorId;                  // EDID
    std::string fullName;                  // FULL
    QuestData data;                        // DATA; constructor defaults from ResetFormData
    std::vector<QuestStage> stages;        // INDX/QSDT runs, in record order
    std::vector<QuestObjective> objectives;    // QOBJ/NNAM/QSTA runs, in record order
    std::string error;
};

// Decodes EDID, FULL, DATA and the INDX/QSDT/NAM0/CNAM and QOBJ/NNAM/QSTA ordered runs above. OBND, SCRI, ICON,
// the stage-item script tags and CTDA are skipped, as are all other unknown tags. Short fixed-size chunks (DATA 8,
// INDX 2, QSDT 1, NAM0 4, QOBJ 4, QSTA 8) are errors.
QuestFields decode_quest(const std::uint8_t* payload, std::size_t size);

class TESQuest final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 71;
    static constexpr std::size_t kDataBytes = QuestFields::kDataBytes;

    TESQuest() noexcept { set_form_type(kFormType); }
    explicit TESQuest(QuestFields fields);
    ~TESQuest() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const QuestData& data() const noexcept { return data_; }

    // QuestData.m_ucEntryType bits the reference tests directly (SetEnabled 0x0060c9c0, SetCompleted 0x0060ca30,
    // SetFailed 0x0060caf0, SetStartsEnabled 0x0060cd00).
    std::uint8_t flags() const noexcept { return data_.flags; }
    bool is_enabled() const noexcept { return (data_.flags & 0x01u) != 0; }
    bool is_completed() const noexcept { return (data_.flags & 0x02u) != 0; }
    bool starts_enabled() const noexcept { return (data_.flags & 0x10u) != 0; }
    bool is_failed() const noexcept { return (data_.flags & 0x40u) != 0; }
    std::uint8_t priority() const noexcept { return data_.priority; }
    float delay_time() const noexcept { return data_.delayTime; }

    const std::vector<QuestStage>& stages() const noexcept { return stages_; }
    std::size_t stage_count() const noexcept { return stages_.size(); }
    const QuestStage* stage(std::size_t index) const noexcept
    {
        return index < stages_.size() ? &stages_[index] : nullptr;
    }
    const std::vector<QuestObjective>& objectives() const noexcept { return objectives_; }
    std::size_t objective_count() const noexcept { return objectives_.size(); }
    const QuestObjective* objective(std::size_t index) const noexcept
    {
        return index < objectives_.size() ? &objectives_[index] : nullptr;
    }

private:
    std::string editorId_;
    std::string fullName_;
    QuestData data_;
    std::vector<QuestStage> stages_;
    std::vector<QuestObjective> objectives_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_quest_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 71 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_quest_form();
