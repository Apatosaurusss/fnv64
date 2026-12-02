#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESTopic (form type 69, record DIAL).
//
// Reference shape: TESForm + TESFullName, DialogueTopicData m_Data at +0x24, float m_fPriority (+0x28),
// BSSimpleList<QuestDialogueInfo*> m_listQuestInfo (+0x2c), BSStringT<char> cDummyPrompt (+0x34),
// int m_iJournalIndex (+0x3c) and the runtime editor ID at +0x40. The port keeps the values a plugin record supplies
// and lets the compiler choose the size. FormIDs stay file-local, as in every other port decoder.
//
// Entry points: constructor 0x00618580, Load 0x00618aa0, Save 0x006189c0 (and the 0x00618960 entry), ClearData/Reset
// 0x0061bcd0, GetOrCreateQuestInfo 0x006195d0, SetDummyPrompt 0x00619010, IsRemappedRumors 0x00619df0.
//
// Load's switch (no default case, so an unknown tag is skipped):
//   EDID 0x44494445  string; SetEditorID_AtRuntime
//   OBND 0x444e424f  readOBNDSubRecord, a 12-byte TESBoundObject volume. Dropped: FNV DIAL records do not carry OBND
//                    (xEdit's FNV DIAL definition has none), and a topic has no bound object in this port.
//   FULL 0x4c4c5546  string; TESFullNameLoader
//   QSTI 0x49545351  uint32 quest FormID. GetOrCreateQuestInfo selects the existing QuestDialogueInfo run for that
//                    quest or appends a new one, then reserves 100 INFO slots (SetSize(old + 100), SetGrowBy(10)).
//                    The reservation is an allocation hint with no decoded content, so only the run is kept.
//   INFC 0x43464e49  uint32 INFO FormID. Appends an INFO_LINK_ELEMENT {nID = id, pInfo = null, nDesiredIndex = -1}
//                    to the run opened by the last QSTI. Ignored when no run is open.
//   INFX 0x58464e49  int32 desired index. Writes it to the link just added by INFC, then, if an earlier link in the
//                    same run points at the same INFO FormID, copies the index there and removes the new duplicate.
//   PNAM 0x4d414e50  float priority; the constructor's 50.0 is the default
//   TDUM 0x4d554454  string dummy prompt; Load reads it through a 0x100-byte buffer
//   DATA 0x41544144  exactly 2 bytes: uint8 topic type/category (0 Topic, 1 Conversation, 2 Combat, 3 Persuasion,
//                    4 Detection, 5 Service, 6 Miscellaneous, 7 Radio) and uint8 flags (0x01 Rumors, 0x02 Top-level)
//   XIDX 0x58444958  int32 journal index
//
// QNAM is not in the switch and is not part of FNV's DIAL record (it is a later game's topic category), so it is not
// modelled. A fixed-size chunk shorter than its reader is a malformed record, not a default.
//
// INFO children are not embedded subrecords: they are separate INFO records in the DIAL's group, created by the data
// handler. Load only records the QSTI quest runs and the INFC/INFX links that point at those INFO FormIDs; this data
// class does the same and does not decode INFO payloads.

// DATA's first byte, as the Creation Kit's dialogue type list numbers it.
enum class DialogueCategory : std::uint8_t
{
    topic = 0,
    conversation = 1,
    combat = 2,
    persuasion = 3,
    detection = 4,
    service = 5,
    miscellaneous = 6,
    radio = 7,
};

// One INFO_LINK_ELEMENT of a QuestDialogueInfo run. On disk the pair is an INFC FormID plus an optional INFX index.
struct TopicInfoLink
{
    FormId info = 0;                    // INFC; file-local INFO FormID
    std::int32_t desiredIndex = -1;     // INFX; -1 until an INFX follows the INFC
};

// One QSTI run: the quest and the INFO links Load accumulates for it.
struct TopicQuestInfo
{
    FormId quest = 0;                            // QSTI
    std::vector<TopicInfoLink> links;            // INFC/INFX, in file order with duplicates collapsed
};

// What a DIAL record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct TopicFields
{
    static constexpr std::size_t kDataBytes = 2;
    static constexpr std::size_t kFormIdBytes = 4;
    static constexpr std::size_t kPriorityBytes = 4;
    static constexpr std::size_t kIndexBytes = 4;
    static constexpr std::size_t kDummyPromptBytes = 0x100;
    static constexpr float kDefaultPriority = 50.0f;

    std::string editorId;                  // EDID
    std::string fullName;                  // FULL
    std::string dummyPrompt;               // TDUM
    std::uint8_t type = 0;                 // DATA +0; DialogueCategory numbering
    std::uint8_t flags = 0;                // DATA +1; bit 0 Rumors, bit 1 Top-level
    float priority = kDefaultPriority;     // PNAM; constructor default
    std::int32_t journalIndex = 0;         // XIDX; constructor default 0
    std::vector<TopicQuestInfo> questInfos;        // QSTI runs, in file order
    std::string error;
};

// Decodes EDID, FULL, TDUM, DATA, PNAM, XIDX and the QSTI/INFC/INFX link runs above. OBND and QNAM are skipped, as
// are all other tags. Short DATA, PNAM, XIDX, QSTI, INFC and INFX chunks are errors.
TopicFields decode_topic(const std::uint8_t* payload, std::size_t size);

class TESTopic final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 69;
    static constexpr std::size_t kDataBytes = TopicFields::kDataBytes;

    TESTopic() noexcept { set_form_type(kFormType); }
    explicit TESTopic(TopicFields fields);
    ~TESTopic() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& dummy_prompt() const noexcept { return dummyPrompt_; }
    std::uint8_t type() const noexcept { return type_; }
    std::uint8_t flags() const noexcept { return flags_; }
    // The DATA type byte seen as the dialogue type/category list.
    DialogueCategory category() const noexcept { return static_cast<DialogueCategory>(type_); }
    // IsRemappedRumors (0x00619df0) and the top-level test read the two DATA flag bits.
    bool is_rumors() const noexcept { return (flags_ & 0x01u) != 0; }
    bool is_top_level() const noexcept { return (flags_ & 0x02u) != 0; }
    float priority() const noexcept { return priority_; }
    std::int32_t journal_index() const noexcept { return journalIndex_; }
    const std::vector<TopicQuestInfo>& quest_infos() const noexcept { return questInfos_; }
    std::size_t quest_info_count() const noexcept { return questInfos_.size(); }
    const TopicQuestInfo* quest_info(std::size_t index) const noexcept
    {
        return index < questInfos_.size() ? &questInfos_[index] : nullptr;
    }

private:
    std::string editorId_;
    std::string fullName_;
    std::string dummyPrompt_;
    std::uint8_t type_ = 0;
    std::uint8_t flags_ = 0;
    float priority_ = TopicFields::kDefaultPriority;
    std::int32_t journalIndex_ = 0;
    std::vector<TopicQuestInfo> questInfos_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_topic_record(void* memory, const void* record, std::size_t recordBytes);

// DIAL has no case in the 104-entry CreateFormOfType table, so this registers through the object entry, as cells,
// worldspaces, references and landscapes do.
void register_topic_form();
