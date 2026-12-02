#include "form_factory.hpp"
#include "tes_ragdoll.hpp"
#include "test_support.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
}

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32(out, bits);
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

std::vector<std::uint8_t> form_id(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

void set_u16(std::vector<std::uint8_t>& data, std::size_t offset, std::uint16_t value)
{
    data[offset] = static_cast<std::uint8_t>(value & 0xff);
    data[offset + 1] = static_cast<std::uint8_t>(value >> 8);
}

void set_u32(std::vector<std::uint8_t>& data, std::size_t offset, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        data[offset + shift / 8] = static_cast<std::uint8_t>((value >> shift) & 0xff);
}

void set_f32(std::vector<std::uint8_t>& data, std::size_t offset, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    set_u32(data, offset, bits);
}

// DATA, 0x0e bytes: four table counts, five enabled flags and the padding byte.
std::vector<std::uint8_t> data_block()
{
    std::vector<std::uint8_t> data(RagdollSaveData::kSize, 0);
    set_u16(data, 0x00, 4);   // foot indices
    set_u16(data, 0x02, 2);   // leg data
    set_u16(data, 0x04, 3);   // head data
    set_u16(data, 0x06, 1);   // grab-arm data
    data[0x08] = 1;           // ragdoll animation
    data[0x09] = 0;           // foot IK
    data[0x0a] = 1;           // look IK
    data[0x0b] = 1;           // grab IK
    data[0x0c] = 0;           // ragdoll feedback
    data[0x0d] = 0xaa;        // layoutPaddingD
    return data;
}

// RAFD, 0x3c bytes: thirteen distinguishable floats and two raw words.
std::vector<std::uint8_t> feedback_block()
{
    std::vector<std::uint8_t> data(RagdollFeedbackData::kSize, 0);
    for (int word = 0; word < 13; ++word)
        set_f32(data, static_cast<std::size_t>(word) * 4, static_cast<float>(word) + 1.5f);
    set_u32(data, 0x34, 0x11223344u);
    set_u32(data, 0x38, 0x55667788u);
    return data;
}

// RAPS, 0x18 bytes: three int16 indices, bool/padding and four floats.
std::vector<std::uint8_t> pose_block()
{
    std::vector<std::uint8_t> data(RagdollPoseMatching::kSize, 0);
    set_u16(data, 0x00, 5);
    set_u16(data, 0x02, static_cast<std::uint16_t>(-2));
    set_u16(data, 0x04, 9);
    data[0x06] = 1;           // ShortTripleFloatPairRecord
    data[0x07] = 0xbb;        // layoutPadding7
    set_f32(data, 0x08, 0.5f);
    set_f32(data, 0x0c, 2.5f);
    set_f32(data, 0x10, 3.5f);
    set_f32(data, 0x14, 4.5f);
    return data;
}

// RAFB: four uint16 entries in file order.
std::vector<std::uint8_t> foot_index_block()
{
    std::vector<std::uint8_t> data;
    for (const int index : {0x0102, 0x0304, 0x0506, 0x0708})
        put_u16(data, static_cast<std::uint16_t>(index));
    return data;
}
} // namespace

TEST_CASE(decode_ragdoll_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RagdollTest"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "MODL", text("meshes\\ragdoll.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x7f));   // texture list, not the model path
    put_tag(payload, "DATA", data_block());
    put_tag(payload, "XNAM", form_id(0x00012345));
    put_tag(payload, "TNAM", form_id(0x00012346));
    put_tag(payload, "RAFD", feedback_block());
    put_tag(payload, "RAFB", foot_index_block());
    put_tag(payload, "RAPS", pose_block());
    put_tag(payload, "ANAM", text("meshes\\anim\\ragdoll.kf"));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));    // unknown tags are skipped

    const auto fields = decode_ragdoll(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("RagdollTest"));
    CHECK_EQ(fields.model, std::string("meshes\\ragdoll.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 10);
    CHECK_EQ(fields.bounds.max[2], 30);

    CHECK(fields.hasSaveData);
    CHECK_EQ(fields.saveData.footIndexCount, 4);
    CHECK_EQ(fields.saveData.legDataCount, 2);
    CHECK_EQ(fields.saveData.headDataCount, 3);
    CHECK_EQ(fields.saveData.grabArmDataCount, 1);
    CHECK(fields.saveData.ragdollAnimationEnabled);
    CHECK(!fields.saveData.footIkEnabled);
    CHECK(fields.saveData.lookIkEnabled);
    CHECK(fields.saveData.grabIkEnabled);
    CHECK(!fields.saveData.ragdollFeedbackEnabled);
    CHECK_EQ(fields.saveData.padding, 0xaa);

    CHECK_EQ(fields.previewActor, 0x00012345u);
    CHECK_EQ(fields.bodyPartData, 0x00012346u);

    CHECK(fields.hasFeedback);
    CHECK_EQ(fields.feedback.feedbackParameter1, 1.5f);
    CHECK_EQ(fields.feedback.heirGain, 2.5f);
    CHECK_EQ(fields.feedback.snapGain, 6.5f);
    CHECK_EQ(fields.feedback.feedbackParameter13, 13.5f);
    CHECK_EQ(fields.feedback.threeFloatsAndTwoIntegers, 0x11223344u);
    CHECK_EQ(fields.feedback.feedbackParameter14, 0x55667788u);

    CHECK_EQ(fields.footIndices.size(), std::size_t{4});
    CHECK_EQ(fields.footIndices[0], 0x0102);
    CHECK_EQ(fields.footIndices[1], 0x0304);
    CHECK_EQ(fields.footIndices[2], 0x0506);
    CHECK_EQ(fields.footIndices[3], 0x0708);

    CHECK(fields.hasPoseMatching);
    CHECK_EQ(fields.poseMatching.firstRagdollFeedbackIndex, 5);
    CHECK_EQ(fields.poseMatching.secondRagdollFeedbackIndex, -2);
    CHECK_EQ(fields.poseMatching.thirdRagdollFeedbackIndex, 9);
    CHECK(fields.poseMatching.shortTripleFloatPairRecord);
    CHECK_EQ(fields.poseMatching.padding, 0xbb);
    CHECK_EQ(fields.poseMatching.shortFlagFloatRecord, 0.5f);
    CHECK_EQ(fields.poseMatching.fourFloatRecord, 2.5f);
    CHECK_EQ(fields.poseMatching.fourFloatParameterBlock, 3.5f);
    CHECK_EQ(fields.poseMatching.fourthParameter, 4.5f);

    CHECK_EQ(fields.animationFile, std::string("meshes\\anim\\ragdoll.kf"));
}

TEST_CASE(decode_ragdoll_keeps_the_reset_defaults_without_fixed_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_ragdoll(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK(!fields.bounds.present);
    CHECK(!fields.hasSaveData);
    CHECK(!fields.hasFeedback);
    CHECK(!fields.hasPoseMatching);
    CHECK(fields.footIndices.empty());
    CHECK_EQ(fields.previewActor, 0u);
    CHECK_EQ(fields.bodyPartData, 0u);
    CHECK(fields.animationFile.empty());

    // ResetFormData (0x005edd00) writes these thirteen floats; the two raw words keep the system block's 10000/30000.
    CHECK_EQ(fields.feedback.feedbackParameter1, 0.8f);
    CHECK_EQ(fields.feedback.heirGain, 0.17f);
    CHECK_EQ(fields.feedback.feedbackParameter3, 0.05f);
    CHECK_EQ(fields.feedback.velGain, 0.6f);
    CHECK_EQ(fields.feedback.feedbackParameter5, 1.0f);
    CHECK_EQ(fields.feedback.snapGain, 0.1f);
    CHECK_EQ(fields.feedback.feedbackParameter7, 0.0f);
    CHECK_EQ(fields.feedback.feedbackParameter8, 3.0f);
    CHECK_EQ(fields.feedback.feedbackParameter9, 0.3f);
    CHECK_EQ(fields.feedback.feedbackParameter10, 0.3f);
    CHECK_EQ(fields.feedback.feedbackParameter11, 3.0f);
    CHECK_EQ(fields.feedback.feedbackParameter12, 14.0f);
    CHECK_EQ(fields.feedback.feedbackParameter13, 18.0f);
    CHECK_EQ(fields.feedback.threeFloatsAndTwoIntegers, 10000u);
    CHECK_EQ(fields.feedback.feedbackParameter14, 30000u);

    // InitDefaults (0x005eda60) through RagdollFeedbackProfile's constructor.
    CHECK_EQ(fields.poseMatching.firstRagdollFeedbackIndex, -1);
    CHECK_EQ(fields.poseMatching.secondRagdollFeedbackIndex, -1);
    CHECK_EQ(fields.poseMatching.thirdRagdollFeedbackIndex, -1);
    CHECK(!fields.poseMatching.shortTripleFloatPairRecord);
    CHECK_EQ(fields.poseMatching.shortFlagFloatRecord, 0.0f);
    CHECK_EQ(fields.poseMatching.fourFloatRecord, 0.0f);
    CHECK_EQ(fields.poseMatching.fourFloatParameterBlock, 0.1f);
    CHECK_EQ(fields.poseMatching.fourthParameter, 0.0f);
}

TEST_CASE(decode_ragdoll_zero_fills_short_fixed_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", std::vector<std::uint8_t>{});
    put_tag(payload, "OBND", std::vector<std::uint8_t>{0xff, 0xff, 0xfe, 0xff});   // only min X/Y
    put_tag(payload, "XNAM", std::vector<std::uint8_t>{0x34, 0x12});
    put_tag(payload, "TNAM", std::vector<std::uint8_t>{});

    std::vector<std::uint8_t> shortData(RagdollSaveData::kSize - 4, 0);
    set_u16(shortData, 0x00, 2);
    set_u16(shortData, 0x02, 1);
    set_u16(shortData, 0x04, 1);
    set_u16(shortData, 0x06, 1);
    shortData[0x08] = 1;   // ragdoll animation only; the rest of the block is absent
    shortData[0x09] = 1;   // foot IK
    put_tag(payload, "DATA", shortData);

    // RAFB has two entries, but only one is present; the second entry must be zero.
    put_tag(payload, "RAFB", std::vector<std::uint8_t>{0x11, 0x22});

    // RAFD carries two floats; the remaining eleven floats and the two words must be zero, not the defaults.
    std::vector<std::uint8_t> shortFeedback(RagdollFeedbackData::kSize, 0);
    set_f32(shortFeedback, 0x00, 1.0f);
    set_f32(shortFeedback, 0x04, 2.0f);
    shortFeedback.resize(8);
    put_tag(payload, "RAFD", shortFeedback);

    // RAPS carries only the three indices.
    std::vector<std::uint8_t> shortPose;
    put_u16(shortPose, 3);
    put_u16(shortPose, 4);
    put_u16(shortPose, 5);
    put_tag(payload, "RAPS", shortPose);

    const auto fields = decode_ragdoll(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK_EQ(fields.previewActor, 0x1234u);
    CHECK_EQ(fields.bodyPartData, 0u);

    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[1], -2);
    CHECK_EQ(fields.bounds.min[2], 0);
    CHECK_EQ(fields.bounds.max[2], 0);

    CHECK_EQ(fields.saveData.footIndexCount, 2);
    CHECK_EQ(fields.saveData.legDataCount, 1);
    CHECK_EQ(fields.saveData.headDataCount, 1);
    CHECK_EQ(fields.saveData.grabArmDataCount, 1);
    CHECK(fields.saveData.ragdollAnimationEnabled);
    CHECK(fields.saveData.footIkEnabled);
    CHECK(!fields.saveData.lookIkEnabled);
    CHECK(!fields.saveData.grabIkEnabled);
    CHECK(!fields.saveData.ragdollFeedbackEnabled);
    CHECK_EQ(fields.saveData.padding, 0u);

    CHECK_EQ(fields.footIndices.size(), std::size_t{2});
    CHECK_EQ(fields.footIndices[0], 0x2211);
    CHECK_EQ(fields.footIndices[1], 0u);

    CHECK(fields.hasFeedback);
    CHECK_EQ(fields.feedback.feedbackParameter1, 1.0f);
    CHECK_EQ(fields.feedback.heirGain, 2.0f);
    CHECK_EQ(fields.feedback.feedbackParameter3, 0.0f);
    CHECK_EQ(fields.feedback.feedbackParameter13, 0.0f);
    CHECK_EQ(fields.feedback.threeFloatsAndTwoIntegers, 0u);
    CHECK_EQ(fields.feedback.feedbackParameter14, 0u);

    CHECK(fields.hasPoseMatching);
    CHECK_EQ(fields.poseMatching.firstRagdollFeedbackIndex, 3);
    CHECK_EQ(fields.poseMatching.secondRagdollFeedbackIndex, 4);
    CHECK_EQ(fields.poseMatching.thirdRagdollFeedbackIndex, 5);
    CHECK(!fields.poseMatching.shortTripleFloatPairRecord);
    CHECK_EQ(fields.poseMatching.shortFlagFloatRecord, 0.0f);
    CHECK_EQ(fields.poseMatching.fourFloatParameterBlock, 0.0f);
}

TEST_CASE(decode_ragdoll_rejects_broken_framing)
{
    // A cut subrecord header.
    std::vector<std::uint8_t> cutHeader{'D', 'A', 'T'};
    auto fields = decode_ragdoll(cutHeader.data(), cutHeader.size());
    CHECK(!fields.error.empty());

    // A declared size past the end of the payload.
    std::vector<std::uint8_t> pastEnd{'D', 'A', 'T', 'A', 0x0e, 0x00, 0x01, 0x02};
    fields = decode_ragdoll(pastEnd.data(), pastEnd.size());
    CHECK(!fields.error.empty());

    // An extended size with no following subrecord.
    std::vector<std::uint8_t> strayExtended{'X', 'X', 'X', 'X', 0x04, 0x00, 0x08, 0x00, 0x00, 0x00};
    fields = decode_ragdoll(strayExtended.data(), strayExtended.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(ragdoll_constructs_through_the_factory)
{
    register_ragdoll_form();

    // The reference's own sizeof assertion for type 99.
    const auto* entry = reference_form_type(99);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x148u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryRagdoll"));
    put_tag(payload, "MODL", text("meshes\\factory.nif"));
    put_tag(payload, "DATA", data_block());
    put_tag(payload, "XNAM", form_id(0x000abcde));
    put_tag(payload, "TNAM", form_id(0x000abcdf));
    put_tag(payload, "RAFD", feedback_block());
    put_tag(payload, "RAFB", foot_index_block());
    put_tag(payload, "RAPS", pose_block());
    put_tag(payload, "ANAM", text("meshes\\anim\\factory.kf"));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(99, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 99u);

    auto* ragdoll = static_cast<BGSRagdoll*>(form);
    CHECK_EQ(ragdoll->editor_id(), std::string("FactoryRagdoll"));
    CHECK_EQ(ragdoll->model(), std::string("meshes\\factory.nif"));
    CHECK(ragdoll->has_save_data());
    CHECK_EQ(ragdoll->foot_index_count(), 4);
    CHECK_EQ(ragdoll->leg_data_count(), 2);
    CHECK_EQ(ragdoll->head_data_count(), 3);
    CHECK_EQ(ragdoll->grab_arm_data_count(), 1);
    CHECK_EQ(ragdoll->preview_actor(), 0x000abcdeu);
    CHECK_EQ(ragdoll->body_part_data(), 0x000abcdfu);
    CHECK(ragdoll->has_feedback());
    CHECK_EQ(ragdoll->feedback().feedbackParameter13, 13.5f);
    CHECK_EQ(ragdoll->foot_indices().size(), std::size_t{4});
    CHECK_EQ(ragdoll->foot_indices()[3], 0x0708);
    CHECK(ragdoll->has_pose_matching());
    CHECK_EQ(ragdoll->pose_matching().fourthParameter, 4.5f);
    CHECK_EQ(ragdoll->animation_file(), std::string("meshes\\anim\\factory.kf"));

    // Registration is one per type.
    CHECK(!register_form_constructor(99, &construct_ragdoll_record));
    form->~FormBase();
}

TEST_CASE(ragdoll_factory_refuses_a_malformed_record)
{
    register_ragdoll_form();
    std::vector<std::uint8_t> payload{'D', 'A', 'T', 'A', 0x20, 0x00, 0x00};

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(99, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
