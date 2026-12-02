#include "tes_quest.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    static_assert(sizeof(value) == sizeof(bits));
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// The engine hands these chunks to a C-string consumer, so the terminator is optional and a missing one means "the
// whole chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(QuestFields& result, const char* tag, std::size_t size, std::size_t minimum)
{
    if (size < minimum)
    {
        result.error = std::string("QUST ") + tag + " is shorter than " + std::to_string(minimum) + " bytes";
        return false;
    }
    return true;
}
} // namespace

QuestFields decode_quest(const std::uint8_t* payload, std::size_t size)
{
    QuestFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // Load's state: the stage and stage item opened by INDX/QSDT, and the objective opened by QOBJ. QSTA closes the
    // stage/stage-item run but leaves the objective open. Pointers are re-taken after every push, because growing the
    // vectors may move their elements.
    QuestStage* stage = nullptr;
    QuestStageItem* item = nullptr;
    QuestObjective* objective = nullptr;
    std::uint8_t itemIndex = 0;
    // PlayerQuestData::Load reads NAM0 only when it directly follows QSDT; the flat scan must do the same.
    bool followsQstd = false;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;
        const std::size_t chunk = field.payloadSize;
        const bool directlyAfterQstd = followsQstd;
        followsQstd = false;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, chunk);
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, chunk);
        }
        else if (tag == "DATA")
        {
            // QuestData is 8 bytes in memory: flags, priority, two padding bytes, then the delay time. Retail QUST
            // records carry a 2-byte DATA, which the reference's zero-filled GetChunkData turns into flags + priority.
            std::uint8_t block[QuestFields::kDataBytes] = {};
            std::memcpy(block, data, chunk < sizeof(block) ? chunk : sizeof(block));
            result.data.flags = block[0];
            result.data.priority = block[1];
            result.data.delayTime = read_f32(block + 4);
        }
        else if (tag == "INDX")
        {
            // Normally 2 bytes {index, done}; the older 8-byte layout carries the same pair first. Any length of at
            // least two bytes supplies the pair.
            if (!require_size(result, "INDX", chunk, QuestFields::kStageHeaderBytes))
                return result;
            QuestStage next;
            next.index = data[0];
            next.done = data[1] != 0;
            result.stages.push_back(std::move(next));
            stage = &result.stages.back();
        }
        else if (tag == "QSDT")
        {
            // PlayerQuestData::Load reads one byte into the item's +0 flags field. The item index is assigned by Load
            // from a record-wide counter, not by the chunk.
            if (!require_size(result, "QSDT", chunk, QuestFields::kStageItemBytes))
                return result;
            if (stage)
            {
                QuestStageItem next;
                next.index = itemIndex++;
                next.flags = data[0];
                stage->items.push_back(std::move(next));
                item = &stage->items.back();
                followsQstd = true;
            }
            // Without an INDX the reference's `if (stage)` fails and the QSDT is dropped.
        }
        else if (tag == "NAM0")
        {
            // Read by PlayerQuestData::Load only on the chunk immediately following QSDT.
            if (!directlyAfterQstd || !item)
                continue;
            if (!require_size(result, "NAM0", chunk, QuestFields::kNextQuestBytes))
                return result;
            item->nextQuest = read_u32(data);
        }
        else if (tag == "CNAM")
        {
            // Zero-byte marker; PlayerQuestData::SetHasLogEntry(true).
            if (item)
                item->hasLogEntry = true;
        }
        else if (tag == "QOBJ")
        {
            // BGSQuestObjective::Load reads the objective's uint32 index and then its NNAM text.
            if (!require_size(result, "QOBJ", chunk, QuestFields::kObjectiveHeaderBytes))
                return result;
            QuestObjective next;
            next.index = read_u32(data);
            result.objectives.push_back(std::move(next));
            objective = &result.objectives.back();
        }
        else if (tag == "NNAM")
        {
            if (objective)
                objective->displayText = read_c_string(data, chunk);
        }
        else if (tag == "QSTA")
        {
            // RegionObjectEntry::Load reads the 8-byte RegionDataEntry pair: reference slot then done flag. Load then
            // closes the current stage/stage-item run and attaches the target to the open objective.
            if (!require_size(result, "QSTA", chunk, QuestFields::kTargetBytes))
                return result;
            if (!objective)
            {
                result.objectives.emplace_back();
                objective = &result.objectives.back();
            }
            QuestObjectiveTarget target;
            target.reference = read_u32(data);
            target.done = read_u32(data + 4);
            objective->targets.push_back(target);
            stage = nullptr;
            item = nullptr;
        }
        // OBND, SCRI, ICON, the stage-item script tags (SCDA/SLSD/SCVR/SCRO/SCHR/SCRV), CTDA and every other tag
        // are skipped: the switch has no default case and those payloads belong to components outside this class.
    }
    return result;
}

TESQuest::TESQuest(QuestFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), data_(fields.data),
      stages_(std::move(fields.stages)), objectives_(std::move(fields.objectives))
{
    set_form_type(kFormType);
}

FormBase* construct_quest_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_quest(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESQuest(std::move(fields));
}

void register_quest_form()
{
    register_form_constructor(TESQuest::kFormType, sizeof(TESQuest), &construct_quest_record);
}
