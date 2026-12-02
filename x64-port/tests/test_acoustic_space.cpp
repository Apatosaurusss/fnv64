#include "form_factory.hpp"
#include "form_registry.hpp"
#include "tes_acoustic_space.hpp"
#include "tes_grass.hpp"
#include "tes_region.hpp"
#include "tes_sound.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <utility>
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
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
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

std::vector<std::uint8_t> word(std::uint32_t value)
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

FormBase* make_test_sound(void* memory, void*)
{
    return new (memory) TESSound();
}

FormBase* make_test_region(void* memory, void*)
{
    return new (memory) TESRegion();
}

FormBase* make_test_grass(void* memory, void*)
{
    return new (memory) TESGrass();
}

struct AcousticSpaceJob
{
    AcousticSpaceFields fields;
};

FormBase* make_test_acoustic_space(void* memory, void* user)
{
    auto* job = static_cast<AcousticSpaceJob*>(user);
    return new (memory) BGSAcousticSpace(std::move(job->fields));
}
} // namespace

TEST_CASE(decode_acoustic_space_reads_every_load_tag)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("DLC01CellAS"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "SNAM", word(0x00000011u));
    put_tag(payload, "SNAM", word(0x00000012u));
    put_tag(payload, "SNAM", word(0x00000013u));
    put_tag(payload, "SNAM", word(0x00000014u));
    put_tag(payload, "SNAM", word(0x00000015u));
    put_tag(payload, "WNAM", word(0xffffffffu));
    put_tag(payload, "RDAT", word(0x00000042u));
    put_tag(payload, "ANAM", word(10));
    put_tag(payload, "INAM", word(0));

    const auto fields = decode_acoustic_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("DLC01CellAS"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[1], 20);
    CHECK_EQ(fields.bounds.max[2], 30);
    CHECK_EQ(fields.dawnSound, 0x11u);
    CHECK_EQ(fields.noonSound, 0x12u);
    CHECK_EQ(fields.duskSound, 0x13u);
    CHECK_EQ(fields.nightSound, 0x14u);
    CHECK_EQ(fields.wallaSound, 0x15u);
    CHECK_EQ(fields.wallaPop, -1);
    CHECK_EQ(fields.region, 0x42u);
    CHECK_EQ(static_cast<std::uint32_t>(fields.environmentType), 10u);
    CHECK(fields.environmentType == CellEnvironmentType::Cave);
    CHECK(!fields.interior);
}

TEST_CASE(decode_acoustic_space_uses_reset_form_data_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(3, 0xaa));

    const auto fields = decode_acoustic_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.dawnSound, 0u);
    CHECK_EQ(fields.noonSound, 0u);
    CHECK_EQ(fields.duskSound, 0u);
    CHECK_EQ(fields.nightSound, 0u);
    CHECK_EQ(fields.wallaSound, 0u);
    CHECK_EQ(fields.wallaPop, 0);
    CHECK_EQ(fields.region, 0u);
    CHECK(fields.environmentType == CellEnvironmentType::Default);
    CHECK(fields.interior);

    // An empty payload decodes to the untouched form.
    const auto empty = decode_acoustic_space(nullptr, 0);
    CHECK(empty.error.empty());
    CHECK(empty.interior);
    CHECK(empty.environmentType == CellEnvironmentType::Default);
    CHECK_EQ(empty.region, 0u);
}

TEST_CASE(decode_acoustic_space_assigns_snam_by_position)
{
    // Positions 1..5 fill dawn/noon/dusk/night/walla; the sixth falls back to dawn, as Load's else branch does.
    std::vector<std::uint8_t> payload;
    for (std::uint32_t sound = 0x21; sound <= 0x26; ++sound)
        put_tag(payload, "SNAM", word(sound));

    const auto fields = decode_acoustic_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.dawnSound, 0x26u);
    CHECK_EQ(fields.noonSound, 0x22u);
    CHECK_EQ(fields.duskSound, 0x23u);
    CHECK_EQ(fields.nightSound, 0x24u);
    CHECK_EQ(fields.wallaSound, 0x25u);
}

TEST_CASE(decode_acoustic_space_zero_fills_short_fixed_width_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>{0xff, 0xff});
    put_tag(payload, "SNAM", std::vector<std::uint8_t>{0x34, 0x12});
    put_tag(payload, "WNAM", std::vector<std::uint8_t>{0xfe});
    put_tag(payload, "RDAT", std::vector<std::uint8_t>{0x02, 0x01});
    put_tag(payload, "ANAM", std::vector<std::uint8_t>{0x0a, 0x00});
    put_tag(payload, "INAM", std::vector<std::uint8_t>{});

    const auto fields = decode_acoustic_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[1], 0);
    CHECK_EQ(fields.bounds.max[2], 0);
    CHECK_EQ(fields.dawnSound, 0x1234u);
    CHECK_EQ(fields.wallaPop, 254);
    CHECK_EQ(fields.region, 0x0102u);
    CHECK(fields.environmentType == CellEnvironmentType::Cave);
    // An empty INAM reads as zero, which Load treats as exterior.
    CHECK(!fields.interior);
}

TEST_CASE(decode_acoustic_space_skips_unknown_tags_and_keeps_decoding)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("not-a-model"));
    put_tag(payload, "SNAM", word(0x0000beefu));
    put_tag(payload, "FNAM", std::vector<std::uint8_t>(7, 0x5a));
    put_tag(payload, "INAM", word(1));

    const auto fields = decode_acoustic_space(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.dawnSound, 0xbeefu);
    CHECK_EQ(fields.noonSound, 0u);
    CHECK(fields.interior);
}

TEST_CASE(decode_acoustic_space_reports_broken_framing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("X"));
    payload.push_back('S');
    payload.push_back('N');
    // Only two bytes of the next tag: the walk must report it rather than read past the end.
    const auto fields = decode_acoustic_space(payload.data(), payload.size());
    CHECK(!fields.error.empty());

    std::vector<std::uint8_t> oversized;
    put_tag(oversized, "SNAM", {});
    // Rewrite the declared size to run past the payload.
    oversized[4] = 9;
    oversized[5] = 0;
    const auto bad = decode_acoustic_space(oversized.data(), oversized.size());
    CHECK(!bad.error.empty());
}

TEST_CASE(acoustic_space_constructs_through_the_factory)
{
    register_acoustic_space_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OldMormonFortAS"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "SNAM", word(0x00000031u));
    put_tag(payload, "SNAM", word(0x00000032u));
    put_tag(payload, "SNAM", word(0x00000033u));
    put_tag(payload, "SNAM", word(0x00000034u));
    put_tag(payload, "SNAM", word(0x00000035u));
    put_tag(payload, "WNAM", word(7));
    put_tag(payload, "RDAT", word(0x00000044u));
    put_tag(payload, "ANAM", word(4));
    put_tag(payload, "INAM", word(1));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(14, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 14u);

    auto* space = static_cast<BGSAcousticSpace*>(form);
    CHECK_EQ(space->editor_id(), std::string("OldMormonFortAS"));
    CHECK_EQ(space->dawn_sound(), 0x31u);
    CHECK_EQ(space->noon_sound(), 0x32u);
    CHECK_EQ(space->dusk_sound(), 0x33u);
    CHECK_EQ(space->night_sound(), 0x34u);
    CHECK_EQ(space->walla_sound(), 0x35u);
    CHECK_EQ(space->walla_pop(), 7);
    CHECK_EQ(space->region(), 0x44u);
    CHECK(space->environment_type() == CellEnvironmentType::Room);
    CHECK(space->interior());
    CHECK(space->bounds().present);
    CHECK_EQ(space->bounds().max[2], 6);
    form->~FormBase();
}

TEST_CASE(acoustic_space_factory_refuses_a_broken_record)
{
    register_acoustic_space_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Broken"));
    payload.push_back('S');
    payload.push_back('N');

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(14, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}

TEST_CASE(acoustic_space_init_resolves_all_typed_form_ids)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId soundId = 0x01000100u;
    constexpr FormId regionId = 0x01000200u;
    constexpr FormId acousticId = 0x01000300u;
    const auto soundHandle = registry.create(soundId, TESSound::kFormType, 0, sizeof(TESSound), &make_test_sound,
                                               nullptr);
    const auto regionHandle = registry.create(regionId, TESRegion::kFormType, 0, sizeof(TESRegion), &make_test_region,
                                               nullptr);
    AcousticSpaceJob job;
    job.fields.dawnSound = soundId;
    job.fields.noonSound = soundId;
    job.fields.duskSound = soundId;
    job.fields.nightSound = soundId;
    job.fields.wallaSound = soundId;
    job.fields.region = regionId;
    const auto acousticHandle = registry.create(acousticId, BGSAcousticSpace::kFormType, 0,
                                                 sizeof(BGSAcousticSpace), &make_test_acoustic_space, &job);
    CHECK(soundHandle != kInvalidHandle);
    CHECK(regionHandle != kInvalidHandle);
    CHECK(acousticHandle != kInvalidHandle);

    auto* acoustic = registry.find_as<BGSAcousticSpace>(acousticId);
    const auto initialized = acoustic->init_item(registry);
    CHECK(initialized.error.empty());
    CHECK_EQ(initialized.missingSounds, 0u);
    CHECK(!initialized.missingRegion);
    CHECK_EQ(acoustic->dawn_sound(), soundId);
    CHECK_EQ(acoustic->noon_sound(), soundId);
    CHECK_EQ(acoustic->dusk_sound(), soundId);
    CHECK_EQ(acoustic->night_sound(), soundId);
    CHECK_EQ(acoustic->walla_sound(), soundId);
    CHECK_EQ(acoustic->region(), regionId);
    CHECK((acoustic->form_flags() & 0x8u) != 0);
    CHECK(registry.matches_index(acousticHandle));
    CHECK(acoustic->init_item(registry).alreadyInitialized);

    CHECK(registry.destroy(acousticHandle));
    CHECK(registry.destroy(regionHandle));
    CHECK(registry.destroy(soundHandle));
}

TEST_CASE(acoustic_space_init_clears_missing_and_wrong_type_links)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId wrongTypeId = 0x01000100u;
    constexpr FormId acousticId = 0x01000300u;
    const auto wrongTypeHandle = registry.create(wrongTypeId, TESGrass::kFormType, 0, sizeof(TESGrass),
                                                   &make_test_grass, nullptr);
    AcousticSpaceJob job;
    job.fields.dawnSound = wrongTypeId;
    job.fields.noonSound = 0x0100dead;
    job.fields.region = wrongTypeId;
    const auto acousticHandle = registry.create(acousticId, BGSAcousticSpace::kFormType, 0,
                                                 sizeof(BGSAcousticSpace), &make_test_acoustic_space, &job);
    CHECK(wrongTypeHandle != kInvalidHandle);
    CHECK(acousticHandle != kInvalidHandle);

    auto* acoustic = registry.find_as<BGSAcousticSpace>(acousticId);
    const auto initialized = acoustic->init_item(registry);
    CHECK(initialized.error.empty());
    CHECK_EQ(initialized.missingSounds, 2u);
    CHECK(initialized.missingRegion);
    CHECK_EQ(acoustic->dawn_sound(), 0u);
    CHECK_EQ(acoustic->noon_sound(), 0u);
    CHECK_EQ(acoustic->region(), 0u);

    CHECK(registry.destroy(acousticHandle));
    CHECK(registry.destroy(wrongTypeHandle));
}
