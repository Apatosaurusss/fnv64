#include "form_factory.hpp"
#include "tes_package.hpp"
#include "test_support.hpp"

#include <array>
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
    form->~FormBase();

    // A subrecord header that declares 12 bytes but supplies 3 is broken framing, not a short chunk.
    std::vector<std::uint8_t> malformed{'P', 'K', 'D', 'T', 0x0c, 0x00, 0x01, 0x02, 0x03};
    alignas(FormBase) unsigned char badMemory[512] = {};
    const char* badError = nullptr;
    CHECK(construct_form(TESPackage::kFormType, badMemory, malformed.data(), malformed.size(), &badError) ==
          nullptr);
    CHECK(badError != nullptr);
}
