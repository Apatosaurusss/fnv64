#include "tes_topic.hpp"

#include <algorithm>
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

std::int32_t read_i32(const std::uint8_t* data) noexcept
{
    return static_cast<std::int32_t>(read_u32(data));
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

bool require_size(TopicFields& result, const char* tag, std::size_t size, std::size_t minimum)
{
    if (size < minimum)
    {
        result.error = std::string("DIAL ") + tag + " is shorter than " + std::to_string(minimum) + " bytes";
        return false;
    }
    return true;
}

// GetOrCreateQuestInfo (0x006195d0) matches an existing run by its quest pointer; zero is not a quest and the call
// returns null, leaving the previous run current. The port matches by the file-local FormID.
std::size_t find_quest_info(const std::vector<TopicQuestInfo>& runs, FormId quest) noexcept
{
    for (std::size_t i = 0; i < runs.size(); ++i)
        if (runs[i].quest == quest)
            return i;
    return runs.size();
}
} // namespace

TopicFields decode_topic(const std::uint8_t* payload, std::size_t size)
{
    TopicFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // QSTI opens a run; INFC/INFX attach to it. An index is used rather than a pointer so growing the vector cannot
    // strand the open run. npos means no run is open, which is Load's null pLastQuestInfo.
    constexpr std::size_t kNoRun = static_cast<std::size_t>(-1);
    std::size_t currentRun = kNoRun;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "TDUM")
        {
            // SetDummyPrompt reads through a 0x100-byte buffer; a longer chunk is truncated to what that buffer holds.
            result.dummyPrompt = read_c_string(data, std::min<std::size_t>(field.payloadSize, TopicFields::kDummyPromptBytes));
        }
        else if (tag == "DATA")
        {
            // Load reads two bytes into DialogueTopicData {type, cFlags}. Retail FNV DIAL records carry a one-byte
            // DATA, which GetChunkData zero-fills, so a short chunk sets the type and leaves the flags at zero.
            std::uint8_t block[TopicFields::kDataBytes] = {};
            std::memcpy(block, data, field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block));
            result.type = block[0];
            result.flags = block[1];
        }
        else if (tag == "PNAM")
        {
            if (!require_size(result, "PNAM", field.payloadSize, TopicFields::kPriorityBytes))
                return result;
            result.priority = read_f32(data);
        }
        else if (tag == "XIDX")
        {
            if (!require_size(result, "XIDX", field.payloadSize, TopicFields::kIndexBytes))
                return result;
            result.journalIndex = read_i32(data);
        }
        else if (tag == "QSTI")
        {
            if (!require_size(result, "QSTI", field.payloadSize, TopicFields::kFormIdBytes))
                return result;
            const FormId quest = read_u32(data);
            // A zero QSTI fails GetOrCreateQuestInfo, so the previous run stays current.
            if (quest != 0)
            {
                currentRun = find_quest_info(result.questInfos, quest);
                if (currentRun == result.questInfos.size())
                {
                    TopicQuestInfo run;
                    run.quest = quest;
                    result.questInfos.push_back(std::move(run));
                }
            }
        }
        else if (tag == "INFC")
        {
            if (!require_size(result, "INFC", field.payloadSize, TopicFields::kFormIdBytes))
                return result;
            // INFC without a preceding QSTI has no owner and is dropped, like Load's `if (pLastQuestInfo)`.
            if (currentRun != kNoRun)
            {
                TopicInfoLink link;
                link.info = read_u32(data);
                link.desiredIndex = -1;
                result.questInfos[currentRun].links.push_back(link);
            }
        }
        else if (tag == "INFX")
        {
            if (!require_size(result, "INFX", field.payloadSize, TopicFields::kIndexBytes))
                return result;
            if (currentRun == kNoRun || result.questInfos[currentRun].links.empty())
                continue;
            auto& links = result.questInfos[currentRun].links;
            const std::int32_t desired = read_i32(data);
            links.back().desiredIndex = desired;
            // Load rewrites the earlier link and removes the one just added when both name the same INFO.
            for (std::size_t i = 0; i + 1 < links.size(); ++i)
            {
                if (links[i].info == links.back().info)
                {
                    links[i].desiredIndex = desired;
                    links.pop_back();
                    break;
                }
            }
        }
        // OBND, QNAM and every other tag are skipped: OBND is not part of FNV's DIAL record, QNAM is not in the Load
        // switch, and the switch has no default case.
    }
    return result;
}

TESTopic::TESTopic(TopicFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)),
      dummyPrompt_(std::move(fields.dummyPrompt)), type_(fields.type), flags_(fields.flags),
      priority_(fields.priority), journalIndex_(fields.journalIndex), questInfos_(std::move(fields.questInfos))
{
    set_form_type(kFormType);
}

FormBase* construct_topic_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_topic(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESTopic(std::move(fields));
}

void register_topic_form()
{
    register_object_constructor(TESTopic::kFormType, sizeof(TESTopic), &construct_topic_record);
}
