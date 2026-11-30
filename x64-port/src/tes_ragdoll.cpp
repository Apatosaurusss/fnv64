#include "tes_ragdoll.hpp"

#include <array>
#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::int16_t read_s16(const std::uint8_t* data) noexcept
{
    return static_cast<std::int16_t>(read_u16(data));
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// The reference reaches its floats through unaligned 32-bit loads, so the bit pattern is copied rather than aliased.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// GetChunkData copies the available bytes into a zeroed block: a short chunk keeps its leading bytes and zero-fills the
// rest, and a longer chunk contributes its leading bytes.
template <std::size_t N>
std::array<std::uint8_t, N> read_zero_filled(const std::uint8_t* data, std::size_t size) noexcept
{
    std::array<std::uint8_t, N> block{};
    std::memcpy(block.data(), data, size < N ? size : N);
    return block;
}

// GetChunkData(editorID, 0x200): an oversized chunk writes a terminator at byte 511 and copies 511 bytes, so the editor
// ID is capped there. A chunk of 0x200 bytes or less is copied whole; the port then stops at the first NUL or the end.
std::string read_editor_id(const std::uint8_t* data, std::size_t size)
{
    const auto copied = size > BGSRagdoll::kEditorIdBytes ? BGSRagdoll::kEditorIdBytes - 1 : size;
    return read_c_string(data, copied);
}

// DATA 0x0e: the packed SaveMetadata image, in its reference field order.
RagdollSaveData decode_save_data(const std::array<std::uint8_t, RagdollSaveData::kSize>& block) noexcept
{
    RagdollSaveData data;
    data.footIndexCount = read_u16(block.data() + 0x00);
    data.legDataCount = read_u16(block.data() + 0x02);
    data.headDataCount = read_u16(block.data() + 0x04);
    data.grabArmDataCount = read_u16(block.data() + 0x06);
    data.ragdollAnimationEnabled = block[0x08] != 0;
    data.footIkEnabled = block[0x09] != 0;
    data.lookIkEnabled = block[0x0a] != 0;
    data.grabIkEnabled = block[0x0b] != 0;
    data.ragdollFeedbackEnabled = block[0x0c] != 0;
    data.padding = block[0x0d];
    return data;
}

// RAFD 0x3c: fifteen 32-bit words, read as the reference's RagdollFeedbackSystemData.
RagdollFeedbackData decode_feedback(const std::array<std::uint8_t, RagdollFeedbackData::kSize>& block) noexcept
{
    RagdollFeedbackData data;
    data.feedbackParameter1 = read_f32(block.data() + 0x00);
    data.heirGain = read_f32(block.data() + 0x04);
    data.feedbackParameter3 = read_f32(block.data() + 0x08);
    data.velGain = read_f32(block.data() + 0x0c);
    data.feedbackParameter5 = read_f32(block.data() + 0x10);
    data.snapGain = read_f32(block.data() + 0x14);
    data.feedbackParameter7 = read_f32(block.data() + 0x18);
    data.feedbackParameter8 = read_f32(block.data() + 0x1c);
    data.feedbackParameter9 = read_f32(block.data() + 0x20);
    data.feedbackParameter10 = read_f32(block.data() + 0x24);
    data.feedbackParameter11 = read_f32(block.data() + 0x28);
    data.feedbackParameter12 = read_f32(block.data() + 0x2c);
    data.feedbackParameter13 = read_f32(block.data() + 0x30);
    data.threeFloatsAndTwoIntegers = read_u32(block.data() + 0x34);
    data.feedbackParameter14 = read_u32(block.data() + 0x38);
    return data;
}

// RAPS 0x18: three int16 indices, the bool/padding pair and four floats.
RagdollPoseMatching decode_pose_matching(const std::array<std::uint8_t, RagdollPoseMatching::kSize>& block) noexcept
{
    RagdollPoseMatching data;
    data.firstRagdollFeedbackIndex = read_s16(block.data() + 0x00);
    data.secondRagdollFeedbackIndex = read_s16(block.data() + 0x02);
    data.thirdRagdollFeedbackIndex = read_s16(block.data() + 0x04);
    data.shortTripleFloatPairRecord = block[0x06] != 0;
    data.padding = block[0x07];
    data.shortFlagFloatRecord = read_f32(block.data() + 0x08);
    data.fourFloatRecord = read_f32(block.data() + 0x0c);
    data.fourFloatParameterBlock = read_f32(block.data() + 0x10);
    data.fourthParameter = read_f32(block.data() + 0x14);
    return data;
}

// RAFB: Load copies GetSize() * 2 bytes into the pre-sized m_kFootIndices array. A short chunk therefore keeps its
// leading entries and zero-fills the rest; a longer one contributes its leading entries. Entries stay in file order.
void decode_foot_indices(const std::uint8_t* data, std::size_t chunk, RagdollFields& result)
{
    const std::size_t count = result.saveData.footIndexCount;
    const std::size_t bytes = count * BGSRagdoll::kFootIndexBytes;
    std::vector<std::uint8_t> block(bytes, 0);
    const std::size_t copied = chunk < bytes ? chunk : bytes;
    if (copied != 0)
        std::memcpy(block.data(), data, copied);

    result.footIndices.resize(count);
    for (std::size_t i = 0; i < count; ++i)
        result.footIndices[i] = read_u16(block.data() + i * BGSRagdoll::kFootIndexBytes);
}
} // namespace

BGSRagdoll::BGSRagdoll(RagdollFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      saveData_(fields.saveData), hasSaveData_(fields.hasSaveData), previewActor_(fields.previewActor),
      bodyPartData_(fields.bodyPartData), feedback_(fields.feedback), hasFeedback_(fields.hasFeedback),
      footIndices_(std::move(fields.footIndices)), poseMatching_(fields.poseMatching),
      hasPoseMatching_(fields.hasPoseMatching), animationFile_(std::move(fields.animationFile))
{
    set_form_type(kFormType);
}

RagdollFields decode_ragdoll(const std::uint8_t* payload, std::size_t size)
{
    RagdollFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // RAFB's width comes from DATA's foot-index count. Find the final DATA chunk first so the tags may appear in any
    // order; a later DATA replaces an earlier one, matching the reference's last-read-wins assignment.
    for (const auto& field : index.fields)
    {
        if (std::string_view(field.type.data(), field.type.size()) != "DATA")
            continue;
        const auto* data = payload + field.payloadOffset;
        result.saveData = decode_save_data(read_zero_filled<RagdollSaveData::kSize>(data, field.payloadSize));
        result.hasSaveData = true;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;
        const std::size_t chunk = field.payloadSize;

        if (tag == "EDID")
        {
            // Load allocates GetChunkSize() bytes but passes 0x200 as the reader's maximum.
            result.editorId = read_editor_id(data, chunk);
        }
        else if (tag == "OBND")
        {
            // readOBNDSubRecord loads two ShortPoint3 corners; a short chunk zero-fills its tail.
            const auto block = read_zero_filled<BGSRagdoll::kBoundDataBytes>(data, chunk);
            for (std::size_t axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(block.data() + axis * 2);
                result.bounds.max[axis] = read_s16(block.data() + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "MODL")
        {
            // MODT is the model texture list, not the path; it is skipped so it cannot overwrite MODL.
            result.model = read_c_string(data, chunk);
        }
        else if (tag == "DATA")
        {
            // Already decoded in the first pass so RAFB knows its width.
        }
        else if (tag == "XNAM")
        {
            // pPreviewActor, kept as the file-local FormID.
            result.previewActor = read_u32(read_zero_filled<BGSRagdoll::kLinkBytes>(data, chunk).data());
        }
        else if (tag == "TNAM")
        {
            // pBodyPartData, kept as the file-local FormID.
            result.bodyPartData = read_u32(read_zero_filled<BGSRagdoll::kLinkBytes>(data, chunk).data());
        }
        else if (tag == "RAFD")
        {
            result.feedback = decode_feedback(read_zero_filled<RagdollFeedbackData::kSize>(data, chunk));
            result.hasFeedback = true;
        }
        else if (tag == "RAFB")
        {
            decode_foot_indices(data, chunk, result);
        }
        else if (tag == "RAPS")
        {
            result.poseMatching =
                decode_pose_matching(read_zero_filled<RagdollPoseMatching::kSize>(data, chunk));
            result.hasPoseMatching = true;
        }
        else if (tag == "ANAM")
        {
            // PoseMatchingData.m_kAnimationFileName.Set over the whole chunk.
            result.animationFile = read_c_string(data, chunk);
        }
        // MODT and every other tag are ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_ragdoll_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_ragdoll(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSRagdoll(std::move(fields));
}

void register_ragdoll_form()
{
    register_form_constructor(BGSRagdoll::kFormType, sizeof(BGSRagdoll), &construct_ragdoll_record);
}
