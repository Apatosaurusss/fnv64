#include "form_factory.hpp"
#include "form_registry.hpp"
#include "tes_grass.hpp"
#include "tes_object_misc.hpp"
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
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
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

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

std::vector<std::uint8_t> form_id(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

// DATA: TESValueForm's int32 followed by TESWeightForm's float.
std::vector<std::uint8_t> data_chunk(std::int32_t value, float weight)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    std::uint32_t bits = 0;
    std::memcpy(&bits, &weight, sizeof(bits));
    put_u32(data, bits);
    return data;
}

FormBase* make_test_sound(void* memory, void*)
{
    return new (memory) TESSound();
}

FormBase* make_test_grass(void* memory, void*)
{
    return new (memory) TESGrass();
}
} // namespace

TEST_CASE(decode_misc_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyMisc"));
    put_tag(payload, "OBND", obnd(-4, -5, -6, 8, 10, 12));
    put_tag(payload, "FULL", text("Scrap Metal"));
    put_tag(payload, "MODL", text("clutter\\scrapmetal.nif"));
    put_tag(payload, "DATA", data_chunk(-250, 2.25f));
    put_tag(payload, "YNAM", form_id(0x11111111));
    put_tag(payload, "ZNAM", form_id(0x22222222));
    put_tag(payload, "RNAM", form_id(0x33333333));

    const auto fields = decode_misc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyMisc"));
    CHECK_EQ(fields.fullName, std::string("Scrap Metal"));
    CHECK_EQ(fields.model, std::string("clutter\\scrapmetal.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -4);
    CHECK_EQ(fields.bounds.min[2], -6);
    CHECK_EQ(fields.bounds.max[0], 8);
    CHECK_EQ(fields.bounds.max[2], 12);
    CHECK_EQ(fields.value, -250);
    CHECK_EQ(fields.weight, 2.25f);
    CHECK_EQ(fields.pickupSound, 0x11111111u);
    CHECK_EQ(fields.putdownSound, 0x22222222u);
    CHECK_EQ(fields.loopingSound, 0x33333333u);
    CHECK(fields.bounds.radius() > 0.0f);
}

TEST_CASE(decode_misc_tolerates_missing_optional_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_misc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.value, 0);
    CHECK_EQ(fields.weight, 0.0f);
    CHECK_EQ(fields.loopingSound, 0u);
    CHECK_EQ(fields.pickupSound, 0u);
    CHECK_EQ(fields.putdownSound, 0u);
}

TEST_CASE(decode_misc_rejects_short_fixed_size_payloads)
{
    // DATA carries TESValueForm's dword and TESWeightForm's float; half of it must not read past the chunk.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{1, 0, 0, 0});

    auto fields = decode_misc(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);

    // OBND has the same 12-byte requirement as STAT.
    std::vector<std::uint8_t> shortBounds;
    put_tag(shortBounds, "OBND", std::vector<std::uint8_t>(8, 0));
    fields = decode_misc(shortBounds.data(), shortBounds.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);
}

TEST_CASE(decode_misc_ignores_unknown_tags_and_non_path_model_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "MODL", text("meshes\\keep.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x5a));   // texture list entry, not a path
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0, 0, 0, 0}); // swap count 0
    put_tag(payload, "DATA", data_chunk(7, 0.5f));

    const auto fields = decode_misc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\keep.nif"));
    CHECK_EQ(fields.value, 7);
    CHECK_EQ(fields.weight, 0.5f);
}

TEST_CASE(misc_constructs_through_the_factory)
{
    register_misc_form();

    // The reference's own sizeof assertion for type 31.
    const auto* entry = reference_form_type(31);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0xacu);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CrateMisc"));
    put_tag(payload, "FULL", text("Crate"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "MODL", text("meshes\\clutter\\crate.nif"));
    put_tag(payload, "DATA", data_chunk(12, 1.5f));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(31, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 31u);

    auto* misc = static_cast<TESObjectMISC*>(form);
    CHECK_EQ(misc->editor_id(), std::string("CrateMisc"));
    CHECK_EQ(misc->full_name(), std::string("Crate"));
    CHECK_EQ(misc->model(), std::string("meshes\\clutter\\crate.nif"));
    CHECK(misc->bounds().present);
    CHECK_EQ(misc->bounds().max[2], 6);
    CHECK_EQ(misc->value(), 12);
    CHECK_EQ(misc->weight(), 1.5f);

    // Registration is one per type.
    CHECK(!register_form_constructor(31, &construct_misc_record));
    form->~FormBase();
}

TEST_CASE(misc_factory_refuses_a_malformed_record)
{
    register_misc_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(31, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}

TEST_CASE(misc_sound_references_resolve_without_pointer_storage)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId soundId = 0x01000100u;
    constexpr FormId wrongTypeId = 0x01000200u;
    const auto soundHandle = registry.create(soundId, TESSound::kFormType, 0, sizeof(TESSound), &make_test_sound,
                                               nullptr);
    const auto wrongTypeHandle = registry.create(wrongTypeId, TESGrass::kFormType, 0, sizeof(TESGrass),
                                                  &make_test_grass, nullptr);
    CHECK(soundHandle != kInvalidHandle);
    CHECK(wrongTypeHandle != kInvalidHandle);

    MiscFields fields;
    fields.loopingSound = soundId;
    fields.pickupSound = wrongTypeId;
    fields.putdownSound = 0x0100deadu;
    TESObjectMISC misc(std::move(fields));
    const auto result = misc.resolve_sound_references(registry);
    CHECK_EQ(result.missingSounds, 2u);
    CHECK_EQ(misc.looping_sound(), soundId);
    CHECK_EQ(misc.pickup_sound(), 0u);
    CHECK_EQ(misc.putdown_sound(), 0u);

    CHECK(registry.destroy(wrongTypeHandle));
    CHECK(registry.destroy(soundHandle));
}
