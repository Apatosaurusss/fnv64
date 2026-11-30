#include "form_factory.hpp"
#include "tes_package.hpp"
#include "test_support.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <initializer_list>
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
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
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

std::vector<std::uint8_t> u32_values(std::initializer_list<std::uint32_t> values)
{
    std::vector<std::uint8_t> data;
    for (const auto value : values)
        put_u32(data, value);
    return data;
}

// One nested POBA/POEA/POCA payload: INAM, SCHR, SCDA, SCTX and TNAM, in the reference loader's order.
std::vector<std::uint8_t> event_action(std::uint32_t idle, std::uint32_t topic, std::uint8_t marker)
{
    std::vector<std::uint8_t> data;
    put_tag(data, "INAM", u32_values({idle}));

    std::vector<std::uint8_t> header(20, 0);
    header[0x04] = 0x03;                        // reference count
    header[0x08] = 0x04;                        // compiled size
    header[0x0C] = 0x02;                        // variable count
    header[0x10] = marker;                      // script type low byte
    header[0x12] = 0x01;                        // enabled flag
    put_tag(data, "SCHR", header);

    put_tag(data, "SCDA", {marker, 0xaa, 0xbb, 0xcc});
    put_tag(data, "SCTX", text("result script"));
    put_tag(data, "TNAM", u32_values({topic}));
    return data;
}

std::vector<std::uint8_t> pkdt(std::uint32_t flags, std::uint8_t type, std::uint16_t behavior,
                               std::uint32_t specific)
{
    std::vector<std::uint8_t> data;
    put_u32(data, flags);
    data.push_back(type);
    data.push_back(0x5a);
    put_u16(data, behavior);
    put_u32(data, specific);
    return data;
}

std::vector<std::uint8_t> location(std::int32_t type, std::uint32_t object, std::int32_t radius)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(type));
    put_u32(data, object);
    put_u32(data, static_cast<std::uint32_t>(radius));
    return data;
}

std::vector<std::uint8_t> target(std::int32_t type, std::uint32_t object, std::int32_t count,
                                 std::uint32_t unknown)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(type));
    put_u32(data, object);
    put_u32(data, static_cast<std::uint32_t>(count));
    put_u32(data, unknown);
    return data;
}

// A distinctive 28-byte condition image: the first byte identifies the blob.
std::vector<std::uint8_t> condition(std::uint8_t marker)
{
    std::vector<std::uint8_t> data(28, 0);
    for (std::size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<std::uint8_t>(marker + i);
    return data;
}
} // namespace

TEST_CASE(decode_package_reads_the_data_flag_words)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("PackageGuard"));
    put_tag(payload, "PKDT", pkdt(0x00300010u, 15, 0x0808u, 0x00050001u));

    const auto fields = decode_package(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("PackageGuard"));
    CHECK_EQ(fields.data.packageFlags, 0x00300010u);
    CHECK_EQ(fields.data.type, 15);
    CHECK_EQ(fields.data.unused, 0x5a);
    CHECK_EQ(fields.data.behaviorFlags, 0x0808u);
    CHECK_EQ(fields.data.specificFlags, 0x00050001u);
}

TEST_CASE(decode_package_reads_type_specific_package_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "PKDD", u32_values({0x00000001u, 0x00000002u, 0x00000003u, 0x00000004u, 0x00000005u,
                                         0x00000006u}));
    put_tag(payload, "PKFD", u32_values({0x00000042u}));
    put_tag(payload, "PKE2", u32_values({0x00000043u}));
    put_tag(payload, "PKW2", u32_values({0x00000010u, 0x00000011u, 0x00000012u, 0x00000013u, 0x00000014u}));
    put_tag(payload, "PKW3", u32_values({0x00000020u, 0x00000021u, 0x00000022u, 0x00000023u, 0x00000024u,
                                         0x00000025u}));
    put_tag(payload, "PKPT", std::vector<std::uint8_t>{0x34, 0x12});
    put_tag(payload, "PSDT", u32_values({static_cast<std::uint32_t>(-90), 60u}));

    const auto fields = decode_package(payload.data(), payload.size());
    CHECK(fields.error.empty());

    CHECK(fields.hasDialogueData);
    CHECK_EQ(fields.dialogueData.words.size(), std::size_t{6});
    for (std::uint32_t index = 0; index < 6; ++index)
        CHECK_EQ(fields.dialogueData.words[index], index + 1);

    CHECK(fields.hasFindData);
    CHECK_EQ(fields.findData.value, 0x42u);
    CHECK(fields.hasEscortData);
    CHECK_EQ(fields.escortData.value, 0x43u);

    CHECK(fields.hasWanderData2);
    CHECK_EQ(fields.wanderData2.words.size(), std::size_t{5});
    for (std::uint32_t index = 0; index < 5; ++index)
        CHECK_EQ(fields.wanderData2.words[index], 0x10u + index);

    CHECK(fields.hasWanderData3);
    CHECK_EQ(fields.wanderData3.words.size(), std::size_t{6});
    for (std::uint32_t index = 0; index < 6; ++index)
        CHECK_EQ(fields.wanderData3.words[index], 0x20u + index);

    CHECK(fields.hasPatrolData);
    CHECK_EQ(fields.patrolData.value, 0x1234u);

    CHECK(fields.hasSchedule);
    CHECK_EQ(fields.schedule.time, -90);
    CHECK_EQ(fields.schedule.duration, 60);
}

TEST_CASE(decode_package_reads_bounds_and_combat_style)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11});
    put_tag(payload, "CNAM", u32_values({0x00045678u}));

    const auto fields = decode_package(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.hasBoundData);
    for (std::uint8_t index = 0; index < 12; ++index)
        CHECK_EQ(fields.boundData[index], index);
    CHECK(fields.hasCombatStyle);
    CHECK_EQ(fields.combatStyle, 0x00045678u);
}

TEST_CASE(decode_package_reads_idle_collection)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLF", std::vector<std::uint8_t>{0x05});
        put_tag(payload, "IDLC", u32_values({3u}));                 // four-byte count form
        put_tag(payload, "IDLT", std::vector<std::uint8_t>{0x00, 0x00, 0xc0, 0x3f}); // 1.5f
        put_tag(payload, "IDLA", u32_values({0x00000111u, 0x00000222u, 0x00000333u}));

        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.idleCollection.present);
        CHECK_EQ(fields.idleCollection.flags, 0x05u);
        CHECK_EQ(fields.idleCollection.count, 3);
        CHECK_EQ(fields.idleCollection.timer, 1.5f);
        CHECK_EQ(fields.idleCollection.idles.size(), std::size_t{3});
        CHECK_EQ(fields.idleCollection.idles[0], 0x00000111u);
        CHECK_EQ(fields.idleCollection.idles[1], 0x00000222u);
        CHECK_EQ(fields.idleCollection.idles[2], 0x00000333u);
    }
    {
        // A one-byte IDLC is copied as a byte, not as the low byte of a four-byte word.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLC", std::vector<std::uint8_t>{2});
        put_tag(payload, "IDLA", u32_values({0x00000444u, 0x00000555u}));

        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.idleCollection.present);
        CHECK_EQ(fields.idleCollection.count, 2);
        CHECK_EQ(fields.idleCollection.idles.size(), std::size_t{2});
        CHECK_EQ(fields.idleCollection.idles[0], 0x00000444u);
        CHECK_EQ(fields.idleCollection.idles[1], 0x00000555u);
    }
    {
        // IDLB/IDLN pass the idle-chunk test but have no switch case; they only create the collection.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLN", std::vector<std::uint8_t>{0xaa, 0xbb});

        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.idleCollection.present);
        CHECK_EQ(fields.idleCollection.flags, 0u);
        CHECK_EQ(fields.idleCollection.count, 0u);
        CHECK(fields.idleCollection.idles.empty());
    }
}

TEST_CASE(decode_package_ignores_mismatched_idle_array)
{
    // BGSIdleCollection::Load copies IDLA only when the chunk size equals count * 4. A short or long array is
    // ignored, and the preallocated slots stay zero.
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLC", u32_values({3u}));
        put_tag(payload, "IDLA", u32_values({0x00000111u, 0x00000222u}));

        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.idleCollection.count, 3);
        CHECK_EQ(fields.idleCollection.idles.size(), std::size_t{3});
        CHECK_EQ(fields.idleCollection.idles[0], 0u);
        CHECK_EQ(fields.idleCollection.idles[1], 0u);
        CHECK_EQ(fields.idleCollection.idles[2], 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLC", u32_values({1u}));
        put_tag(payload, "IDLA", u32_values({0x00000111u, 0x00000222u}));

        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.idleCollection.count, 1);
        CHECK_EQ(fields.idleCollection.idles.size(), std::size_t{1});
        CHECK_EQ(fields.idleCollection.idles[0], 0u);
    }
}

TEST_CASE(decode_package_reads_event_actions)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "POBA", event_action(0x00000100u, 0x00000200u, 0x00));
    put_tag(payload, "POEA", event_action(0x00000300u, 0x00000400u, 0x01));
    put_tag(payload, "POCA", event_action(0x00000500u, 0x00000600u, 0x02));

    const auto fields = decode_package(payload.data(), payload.size());
    CHECK(fields.error.empty());

    CHECK(fields.onBegin.present);
    CHECK_EQ(fields.onBegin.idle, 0x00000100u);
    CHECK_EQ(fields.onBegin.scriptHeader.referenceCount, 3u);
    CHECK_EQ(fields.onBegin.scriptHeader.compiledSize, 4u);
    CHECK_EQ(fields.onBegin.scriptHeader.variableCount, 2u);
    CHECK_EQ(fields.onBegin.scriptHeader.type, 0x00u);
    CHECK_EQ(fields.onBegin.scriptHeader.flags, 0x01u);
    CHECK_EQ(fields.onBegin.scriptData.size(), std::size_t{4});
    CHECK_EQ(fields.onBegin.scriptData[0], 0x00u);
    CHECK_EQ(fields.onBegin.scriptData[3], 0xccu);
    CHECK_EQ(fields.onBegin.scriptSource, std::string("result script"));
    CHECK_EQ(fields.onBegin.topic, 0x00000200u);

    CHECK(fields.onEnd.present);
    CHECK_EQ(fields.onEnd.idle, 0x00000300u);
    CHECK_EQ(fields.onEnd.scriptHeader.type, 0x01u);
    CHECK_EQ(fields.onEnd.scriptData[0], 0x01u);
    CHECK_EQ(fields.onEnd.topic, 0x00000400u);

    CHECK(fields.onChange.present);
    CHECK_EQ(fields.onChange.idle, 0x00000500u);
    CHECK_EQ(fields.onChange.scriptHeader.type, 0x02u);
    CHECK_EQ(fields.onChange.scriptData[0], 0x02u);
    CHECK_EQ(fields.onChange.topic, 0x00000600u);
}

TEST_CASE(decode_package_stops_event_action_at_tnam)
{
    // PackageEventAction::Load leaves its nested loop at TNAM, so later INAM chunks are not read.
    std::vector<std::uint8_t> event;
    put_tag(event, "INAM", u32_values({0x00000011u}));
    put_tag(event, "TNAM", u32_values({0x00000022u}));
    put_tag(event, "INAM", u32_values({0x00000033u}));

    std::vector<std::uint8_t> payload;
    put_tag(payload, "POBA", event);

    const auto fields = decode_package(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.onBegin.present);
    CHECK_EQ(fields.onBegin.idle, 0x00000011u);
    CHECK_EQ(fields.onBegin.topic, 0x00000022u);
}

TEST_CASE(decode_package_keeps_location_and_target_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "PLDT", location(6, 0x00000000u, 2500));
    put_tag(payload, "PLD2", location(1, 0x00012345u, 128));
    put_tag(payload, "PLD2", location(3, 0x00023456u, 256));
    put_tag(payload, "PTDT", target(0, 0x00000014u, 1024, 0));
    put_tag(payload, "PTD2", target(2, 0x00034567u, 7, 0));

    const auto fields = decode_package(payload.data(), payload.size());
    CHECK(fields.error.empty());

    // PLDT: type, object, radius, 12 bytes.
    CHECK_EQ(fields.locations.size(), std::size_t{1});
    CHECK_EQ(fields.locations[0].type, 6);
    CHECK_EQ(fields.locations[0].object, 0x00000000u);
    CHECK_EQ(fields.locations[0].radius, 2500);

    // PLD2 repeats, and the list keeps the authored order.
    CHECK_EQ(fields.secondLocations.size(), std::size_t{2});
    CHECK_EQ(fields.secondLocations[0].type, 1);
    CHECK_EQ(fields.secondLocations[0].object, 0x00012345u);
    CHECK_EQ(fields.secondLocations[0].radius, 128);
    CHECK_EQ(fields.secondLocations[1].type, 3);
    CHECK_EQ(fields.secondLocations[1].object, 0x00023456u);
    CHECK_EQ(fields.secondLocations[1].radius, 256);

    // PTDT: type, object, count, unknown, 16 bytes.
    CHECK_EQ(fields.targets.size(), std::size_t{1});
    CHECK_EQ(fields.targets[0].type, 0);
    CHECK_EQ(fields.targets[0].object, 0x00000014u);
    CHECK_EQ(fields.targets[0].count, 1024);
    CHECK_EQ(fields.targets[0].unknown, 0u);

    CHECK_EQ(fields.secondTargets.size(), std::size_t{1});
    CHECK_EQ(fields.secondTargets[0].type, 2);
    CHECK_EQ(fields.secondTargets[0].object, 0x00034567u);
    CHECK_EQ(fields.secondTargets[0].count, 7);
}

TEST_CASE(decode_package_keeps_condition_blob_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CTDA", condition(0x20));
    put_tag(payload, "CTDA", condition(0x50));
    put_tag(payload, "CTDA", condition(0x90));

    const auto fields = decode_package(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.conditions.size(), std::size_t{3});
    const std::array<std::uint8_t, 3> markers{0x20, 0x50, 0x90};
    for (std::size_t index = 0; index < fields.conditions.size(); ++index)
    {
        const auto marker = markers[index];
        CHECK_EQ(fields.conditions[index].size(), std::size_t{28});
        CHECK_EQ(fields.conditions[index][0], marker);
        CHECK_EQ(fields.conditions[index][27], static_cast<std::uint8_t>(marker + 27));
    }
}

TEST_CASE(decode_package_uses_defaults)
{
    const auto fields = decode_package(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK_EQ(fields.data.packageFlags, 0u);
    // ResetFormData stores 0xff in type, so a record without PKDT keeps the unset package type.
    CHECK_EQ(fields.data.type, PackageData::kDefaultType);
    CHECK_EQ(fields.data.type, 0xffu);
    CHECK_EQ(fields.data.behaviorFlags, 0u);
    CHECK_EQ(fields.data.specificFlags, 0u);
    CHECK(fields.locations.empty());
    CHECK(fields.secondLocations.empty());
    CHECK(fields.targets.empty());
    CHECK(fields.secondTargets.empty());
    CHECK(fields.conditions.empty());

    CHECK(!fields.hasBoundData);
    for (const auto byte : fields.boundData)
        CHECK_EQ(byte, 0u);
    CHECK(!fields.hasDialogueData);
    for (const auto word : fields.dialogueData.words)
        CHECK_EQ(word, 0u);
    CHECK(!fields.hasFindData);
    CHECK_EQ(fields.findData.value, 0u);
    CHECK(!fields.hasEscortData);
    CHECK_EQ(fields.escortData.value, 0u);
    CHECK(!fields.hasWanderData2);
    for (const auto word : fields.wanderData2.words)
        CHECK_EQ(word, 0u);
    CHECK(!fields.hasWanderData3);
    for (const auto word : fields.wanderData3.words)
        CHECK_EQ(word, 0u);
    CHECK(!fields.hasPatrolData);
    CHECK_EQ(fields.patrolData.value, 0u);
    CHECK(!fields.hasSchedule);
    CHECK_EQ(fields.schedule.time, 0);
    CHECK_EQ(fields.schedule.duration, 0);
    CHECK(!fields.hasCombatStyle);
    CHECK_EQ(fields.combatStyle, 0u);

    CHECK(!fields.idleCollection.present);
    CHECK_EQ(fields.idleCollection.flags, 0u);
    CHECK_EQ(fields.idleCollection.count, 0u);
    CHECK_EQ(fields.idleCollection.timer, 0.0f);
    CHECK(fields.idleCollection.idles.empty());

    CHECK(!fields.onBegin.present);
    CHECK(!fields.onEnd.present);
    CHECK(!fields.onChange.present);
    CHECK_EQ(fields.onBegin.idle, 0u);
    CHECK_EQ(fields.onBegin.topic, 0u);
    CHECK_EQ(fields.onBegin.scriptHeader.type, 0u);
    CHECK_EQ(fields.onBegin.scriptHeader.flags, 0u);
    CHECK(fields.onBegin.scriptData.empty());
    CHECK(fields.onBegin.scriptSource.empty());

    TESPackage package;
    CHECK_EQ(package.form_type(), TESPackage::kFormType);
    CHECK(package.editor_id().empty());
    CHECK_EQ(package.package_flags(), 0u);
    CHECK_EQ(package.package_type(), 0xffu);
    CHECK_EQ(package.behavior_flags(), 0u);
    CHECK_EQ(package.specific_flags(), 0u);
    CHECK(package.locations().empty());
    CHECK(package.second_locations().empty());
    CHECK(package.targets().empty());
    CHECK(package.second_targets().empty());
    CHECK(package.conditions().empty());

    CHECK(!package.has_bound_data());
    CHECK(!package.has_dialogue_data());
    CHECK(!package.has_find_data());
    CHECK(!package.has_escort_data());
    CHECK(!package.has_wander_data2());
    CHECK(!package.has_wander_data3());
    CHECK(!package.has_patrol_data());
    CHECK(!package.has_schedule());
    CHECK(!package.has_combat_style());
    CHECK(!package.idle_collection().present);
    CHECK(!package.on_begin().present);
    CHECK(!package.on_end().present);
    CHECK(!package.on_change().present);
}

TEST_CASE(decode_package_zero_fills_short_fixed_chunks)
{
    {
        // Retail PACK records carry 8-byte PKDT chunks; the trailing specific-flag word is zero.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PKDT", {0x11, 0x00, 0x00, 0x00, 0x06, 0x00, 0x22, 0x00});
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.data.packageFlags, 0x11u);
        CHECK_EQ(fields.data.type, 6);
        CHECK_EQ(fields.data.behaviorFlags, 0x22u);
        CHECK_EQ(fields.data.specificFlags, 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PLDT", {0x03, 0x00, 0x00, 0x00, 0x34, 0x12, 0x00, 0x00});
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.locations.size(), std::size_t{1});
        CHECK_EQ(fields.locations[0].type, 3);
        CHECK_EQ(fields.locations[0].object, 0x1234u);
        CHECK_EQ(fields.locations[0].radius, 0);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PTDT", {0x02, 0x00, 0x00, 0x00, 0x55, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00});
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.targets.size(), std::size_t{1});
        CHECK_EQ(fields.targets[0].type, 2);
        CHECK_EQ(fields.targets[0].object, 0x55u);
        CHECK_EQ(fields.targets[0].count, 7);
        CHECK_EQ(fields.targets[0].unknown, 0u);
    }
    {
        // Retail CTDA chunks are 20 bytes; the run-on type and reference words zero-fill.
        std::vector<std::uint8_t> payload;
        std::vector<std::uint8_t> shortCondition(20, 0);
        shortCondition[0] = 0x60;
        shortCondition[7] = 0x40; // comparison value 2.0f at +4
        put_tag(payload, "CTDA", shortCondition);
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.conditions.size(), std::size_t{1});
        CHECK_EQ(fields.conditions[0].size(), std::size_t{28});
        CHECK_EQ(fields.conditions[0][0], 0x60u);
        CHECK_EQ(fields.conditions[0][7], 0x40u);
        for (std::size_t index = 20; index < 28; ++index)
            CHECK_EQ(fields.conditions[0][index], 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", {0x01, 0x02, 0x03, 0x04});
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.hasBoundData);
        CHECK_EQ(fields.boundData[0], 0x01u);
        CHECK_EQ(fields.boundData[3], 0x04u);
        for (std::size_t index = 4; index < kPackageBoundDataBytes; ++index)
            CHECK_EQ(fields.boundData[index], 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PKDD", {0x78, 0x56, 0x34, 0x12});
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.hasDialogueData);
        CHECK_EQ(fields.dialogueData.words[0], 0x12345678u);
        for (std::size_t index = 1; index < fields.dialogueData.words.size(); ++index)
            CHECK_EQ(fields.dialogueData.words[index], 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PKPT", {0x9a});
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.hasPatrolData);
        CHECK_EQ(fields.patrolData.value, 0x9au);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "PKW3", {0x11, 0x00, 0x00, 0x00, 0x22, 0x00, 0x00, 0x00});
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.hasWanderData3);
        CHECK_EQ(fields.wanderData3.words[0], 0x11u);
        CHECK_EQ(fields.wanderData3.words[1], 0x22u);
        for (std::size_t index = 2; index < fields.wanderData3.words.size(); ++index)
            CHECK_EQ(fields.wanderData3.words[index], 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLT", {0x00, 0x00});
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.idleCollection.present);
        CHECK_EQ(fields.idleCollection.timer, 0.0f);
    }
    {
        // INAM and TNAM are four-byte readers, and SCHR is the 20-byte ScriptHeader; each short chunk zero-fills.
        std::vector<std::uint8_t> event;
        put_tag(event, "INAM", {0x11, 0x00});
        put_tag(event, "SCHR", {0x01, 0x02, 0x03, 0x04, 0x05, 0x06});
        put_tag(event, "TNAM", {0x22, 0x00});

        std::vector<std::uint8_t> payload;
        put_tag(payload, "POBA", event);
        const auto fields = decode_package(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK(fields.onBegin.present);
        CHECK_EQ(fields.onBegin.idle, 0x11u);
        CHECK_EQ(fields.onBegin.scriptHeader.unused, 0x04030201u);
        CHECK_EQ(fields.onBegin.scriptHeader.referenceCount, 0x00000605u);
        CHECK_EQ(fields.onBegin.scriptHeader.compiledSize, 0u);
        CHECK_EQ(fields.onBegin.scriptHeader.variableCount, 0u);
        CHECK_EQ(fields.onBegin.scriptHeader.type, 0u);
        CHECK_EQ(fields.onBegin.scriptHeader.flags, 0u);
        CHECK_EQ(fields.onBegin.topic, 0x22u);
    }
}

TEST_CASE(package_constructs_through_the_factory)
{
    register_package_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryPackage"));
    put_tag(payload, "PKDT", pkdt(0x00000001u, 12, 0x0008u, 0x00000020u));
    put_tag(payload, "PLDT", location(6, 0x00000000u, 4096));
    put_tag(payload, "PLD2", location(1, 0x00001001u, 64));
    put_tag(payload, "PTDT", target(1, 0x00002002u, 3, 0));
    put_tag(payload, "CTDA", condition(0x30));
    put_tag(payload, "OBND", {0x10, 0x20, 0x30, 0x40});
    put_tag(payload, "PKDD", u32_values({1u, 2u, 3u, 4u, 5u, 6u}));
    put_tag(payload, "PSDT", u32_values({120u, 30u}));
    put_tag(payload, "CNAM", u32_values({0x00000099u}));
    put_tag(payload, "IDLF", {0x01});
    put_tag(payload, "IDLC", u32_values({1u}));
    put_tag(payload, "IDLA", u32_values({0x00000077u}));
    put_tag(payload, "POBA", event_action(0x00000044u, 0x00000055u, 0x03));
    put_tag(payload, "ZZZZ", {0x55, 0x66}); // unknown tag is skipped

    alignas(FormBase) unsigned char memory[4096] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(TESPackage::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 73u);

    auto* package = static_cast<TESPackage*>(form);
    CHECK_EQ(package->editor_id(), std::string("FactoryPackage"));
    CHECK_EQ(package->package_flags(), 1u);
    CHECK_EQ(package->package_type(), 12);
    CHECK_EQ(package->behavior_flags(), 8u);
    CHECK_EQ(package->specific_flags(), 0x20u);
    CHECK_EQ(package->locations().size(), std::size_t{1});
    CHECK_EQ(package->locations()[0].radius, 4096);
    CHECK_EQ(package->second_locations().size(), std::size_t{1});
    CHECK_EQ(package->second_locations()[0].object, 0x00001001u);
    CHECK_EQ(package->targets().size(), std::size_t{1});
    CHECK_EQ(package->targets()[0].object, 0x00002002u);
    CHECK_EQ(package->targets()[0].count, 3);
    CHECK_EQ(package->conditions().size(), std::size_t{1});
    CHECK_EQ(package->conditions()[0][0], 0x30u);
    CHECK(package->has_bound_data());
    CHECK_EQ(package->bound_data()[0], 0x10u);
    CHECK_EQ(package->bound_data()[3], 0x40u);
    CHECK(package->has_dialogue_data());
    CHECK_EQ(package->dialogue_data().words[5], 6u);
    CHECK(package->has_schedule());
    CHECK_EQ(package->schedule().time, 120);
    CHECK_EQ(package->schedule().duration, 30);
    CHECK(package->has_combat_style());
    CHECK_EQ(package->combat_style(), 0x99u);
    CHECK(package->idle_collection().present);
    CHECK_EQ(package->idle_collection().flags, 1u);
    CHECK_EQ(package->idle_collection().count, 1);
    CHECK_EQ(package->idle_collection().idles.size(), std::size_t{1});
    CHECK_EQ(package->idle_collection().idles[0], 0x77u);
    CHECK(package->on_begin().present);
    CHECK_EQ(package->on_begin().idle, 0x44u);
    CHECK_EQ(package->on_begin().topic, 0x55u);
    CHECK_EQ(package->on_begin().scriptHeader.type, 0x03u);
    CHECK_EQ(package->on_begin().scriptSource, std::string("result script"));
    form->~FormBase();

    // A subrecord header that declares 12 bytes but supplies 3 is broken framing, not a short chunk.
    std::vector<std::uint8_t> malformed{'P', 'K', 'D', 'T', 0x0c, 0x00, 0x01, 0x02, 0x03};
    alignas(FormBase) unsigned char badMemory[512] = {};
    const char* badError = nullptr;
    CHECK(construct_form(TESPackage::kFormType, badMemory, malformed.data(), malformed.size(), &badError) ==
          nullptr);
    CHECK(badError != nullptr);
}
