#include "form_factory.hpp"
#include "form_registry.hpp"
#include "tes_grass.hpp"
#include "tes_impact_data.hpp"
#include "tes_sound.hpp"
#include "tes_texture_set.hpp"
#include "test_support.hpp"

#include <cstddef>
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

FormBase* make_test_sound(void* memory, void*)
{
    return new (memory) TESSound();
}

FormBase* make_test_grass(void* memory, void*)
{
    return new (memory) TESGrass();
}

FormBase* make_test_texture_set(void* memory, void* user)
{
    return new (memory) TESTextureSet(std::move(*static_cast<TextureSetFields*>(user)));
}

FormBase* make_test_impact(void* memory, void* user)
{
    return new (memory) BGSImpactData(std::move(*static_cast<ImpactFields*>(user)));
}

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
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

// The current DATA block (form version >= 10), 0x18 bytes.
std::vector<std::uint8_t> data_block()
{
    std::vector<std::uint8_t> data(ImpactData::kSize, 0);
    set_f32(data, 0x00, 0.75f);
    set_u32(data, 0x04, kImpactOrientProjVector);
    set_f32(data, 0x08, 22.5f);
    set_f32(data, 0x0c, 12.0f);
    set_u32(data, 0x10, 2);                       // SILENT
    data[0x14] = kImpactFlagUseTextureSetDecalData;          // cFlags
    data[0x15] = 0xaa;                            // layoutPadding15
    data[0x16] = 0xbb;
    data[0x17] = 0xcc;
    return data;
}

// DODT (DecalData), 0x24 bytes at the reference offsets.
std::vector<std::uint8_t> decal_block()
{
    std::vector<std::uint8_t> data(ImpactDecalData::kSize, 0);
    set_f32(data, 0x00, 10.0f);   // decal min width
    set_f32(data, 0x04, 40.0f);   // decal max width
    set_f32(data, 0x08, 11.0f);   // decal min height
    set_f32(data, 0x0c, 41.0f);   // decal max height
    set_f32(data, 0x10, 48.0f);   // projection depth
    set_f32(data, 0x14, 6.0f);    // shininess
    set_f32(data, 0x18, 1.5f);    // parallax scale
    data[0x1c] = 3;               // parallax passes
    data[0x1d] = 0x02;            // decal flags
    data[0x1e] = 0xdd;
    data[0x1f] = 0xee;
    set_u32(data, 0x20, 0x11223344u);   // iColor
    return data;
}

// The legacy DATA block (form version < 10), 0x38 bytes.
std::vector<std::uint8_t> old_data_block()
{
    std::vector<std::uint8_t> data(ImpactOldData::kSize, 0);
    set_f32(data, 0x00, 4.0f);    // decal min width
    set_f32(data, 0x04, 0.5f);    // effect duration
    set_f32(data, 0x08, 2.0f);    // parallax scale
    set_u32(data, 0x0c, kImpactOrientProjVector);
    data[0x10] = 0x01;            // cFlags
    data[0x11] = 3;               // parallax passes
    set_f32(data, 0x14, 18.0f);   // decal max width
    set_f32(data, 0x18, 40.0f);   // projection depth
    set_f32(data, 0x1c, 6.0f);    // decal min height
    set_f32(data, 0x20, 24.0f);   // decal max height
    set_f32(data, 0x24, 9.0f);    // shininess
    set_f32(data, 0x28, 30.0f);   // angle threshold
    set_f32(data, 0x2c, 20.0f);   // placement radius
    set_u32(data, 0x30, 0x55667788u);   // iColor
    set_u32(data, 0x34, 0);       // LOUD
    return data;
}
} // namespace

TEST_CASE(decode_impact_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyImpact"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "MODL", text("meshes\\effects\\impact.nif"));
    put_tag(payload, "DATA", data_block());
    put_tag(payload, "DODT", decal_block());
    put_tag(payload, "DNAM", form_id(0x00012345));
    put_tag(payload, "SNAM", form_id(0x00012346));
    put_tag(payload, "NAM1", form_id(0x00012347));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));   // unknown tags are skipped

    const auto fields = decode_impact(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyImpact"));
    CHECK_EQ(fields.model, std::string("meshes\\effects\\impact.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 10);
    CHECK_EQ(fields.bounds.max[2], 30);

    CHECK(fields.hasData);
    CHECK_EQ(fields.data.effectDuration, 0.75f);
    CHECK_EQ(fields.data.orientation, static_cast<std::uint32_t>(kImpactOrientProjVector));
    CHECK_EQ(fields.data.angleThreshold, 22.5f);
    CHECK_EQ(fields.data.placementRadius, 12.0f);
    CHECK_EQ(fields.data.soundLevel, 2u);
    CHECK_EQ(fields.data.flags, kImpactFlagUseTextureSetDecalData);
    CHECK_EQ(fields.data.padding[0], 0xaa);
    CHECK_EQ(fields.data.padding[2], 0xcc);

    CHECK(fields.hasDecal);
    CHECK_EQ(fields.decal.decalMinWidth, 10.0f);
    CHECK_EQ(fields.decal.decalMaxWidth, 40.0f);
    CHECK_EQ(fields.decal.decalMinHeight, 11.0f);
    CHECK_EQ(fields.decal.decalMaxHeight, 41.0f);
    CHECK_EQ(fields.decal.projectionDepth, 48.0f);
    CHECK_EQ(fields.decal.shininess, 6.0f);
    CHECK_EQ(fields.decal.parallaxScale, 1.5f);
    CHECK_EQ(fields.decal.parallaxPasses, 3u);
    CHECK_EQ(fields.decal.flags, 0x02u);
    CHECK_EQ(fields.decal.padding[0], 0xdd);
    CHECK_EQ(fields.decal.padding[1], 0xee);
    CHECK_EQ(fields.decal.color, 0x11223344u);

    CHECK_EQ(fields.decalTextureSet, 0x00012345u);
    CHECK_EQ(fields.impactSound, 0x00012346u);
    CHECK_EQ(fields.secondarySound, 0x00012347u);
}

TEST_CASE(decode_impact_keeps_the_reset_defaults_without_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_impact(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK(!fields.bounds.present);
    CHECK(!fields.hasData);
    CHECK(!fields.hasDecal);

    // ResetFormData (0x0058dc90).
    CHECK_EQ(fields.data.effectDuration, 0.25f);
    CHECK_EQ(fields.data.orientation, static_cast<std::uint32_t>(kImpactOrientProjReflect));
    CHECK_EQ(fields.data.angleThreshold, 15.0f);
    CHECK_EQ(fields.data.placementRadius, 16.0f);
    CHECK_EQ(fields.data.soundLevel, 1u);   // NORMAL
    CHECK_EQ(fields.data.flags, 0u);

    // DecalData::DecalData (0x00593240).
    CHECK_EQ(fields.decal.decalMinWidth, 8.0f);
    CHECK_EQ(fields.decal.decalMaxWidth, 32.0f);
    CHECK_EQ(fields.decal.decalMinHeight, 8.0f);
    CHECK_EQ(fields.decal.decalMaxHeight, 32.0f);
    CHECK_EQ(fields.decal.projectionDepth, 32.0f);
    CHECK_EQ(fields.decal.shininess, 4.0f);
    CHECK_EQ(fields.decal.parallaxScale, 1.0f);
    CHECK_EQ(fields.decal.parallaxPasses, 4u);
    CHECK_EQ(fields.decal.flags, 0u);
    CHECK_EQ(fields.decal.color, 0xffffffffu);

    CHECK_EQ(fields.decalTextureSet, 0u);
    CHECK_EQ(fields.impactSound, 0u);
    CHECK_EQ(fields.secondarySound, 0u);
}

TEST_CASE(decode_impact_reads_the_legacy_56_byte_data_block)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", old_data_block());

    const auto fields = decode_impact(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.hasData);
    CHECK(fields.hasDecal);

    // Load zeroes Data and copies only five scalars from the old block.
    CHECK_EQ(fields.data.effectDuration, 0.5f);
    CHECK_EQ(fields.data.orientation, static_cast<std::uint32_t>(kImpactOrientProjVector));
    CHECK_EQ(fields.data.angleThreshold, 30.0f);
    CHECK_EQ(fields.data.placementRadius, 20.0f);
    CHECK_EQ(fields.data.soundLevel, 0u);   // LOUD
    CHECK_EQ(fields.data.flags, 0u);

    // The remaining old fields go into DData.
    CHECK_EQ(fields.decal.decalMinWidth, 4.0f);
    CHECK_EQ(fields.decal.decalMaxWidth, 18.0f);
    CHECK_EQ(fields.decal.decalMinHeight, 6.0f);
    CHECK_EQ(fields.decal.decalMaxHeight, 24.0f);
    CHECK_EQ(fields.decal.projectionDepth, 40.0f);
    CHECK_EQ(fields.decal.shininess, 9.0f);
    CHECK_EQ(fields.decal.parallaxScale, 2.0f);
    CHECK_EQ(fields.decal.parallaxPasses, 3u);
    CHECK_EQ(fields.decal.flags, 0x01u);
    CHECK_EQ(fields.decal.color, 0x55667788u);
}

TEST_CASE(decode_impact_rejects_short_fixed_size_payloads)
{
    // DATA is loaded as a 0x18-byte struct (or exactly 0x38 legacy); one byte less must not silently default.
    std::vector<std::uint8_t> shortData;
    put_tag(shortData, "EDID", text("ShortData"));
    put_tag(shortData, "DATA", std::vector<std::uint8_t>(ImpactData::kSize - 1, 0));

    auto fields = decode_impact(shortData.data(), shortData.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);

    // DODT is one 0x24-byte read in DecalData::Load.
    std::vector<std::uint8_t> shortDecal;
    put_tag(shortDecal, "DODT", std::vector<std::uint8_t>(ImpactDecalData::kSize - 1, 0));
    fields = decode_impact(shortDecal.data(), shortDecal.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DODT") != std::string::npos);

    // The two sounds and the texture set are FormIDs, so a two-byte chunk is malformed.
    for (const char* tag : {"DNAM", "SNAM", "NAM1"})
    {
        std::vector<std::uint8_t> shortLink;
        put_tag(shortLink, tag, std::vector<std::uint8_t>{0x01, 0x02});
        fields = decode_impact(shortLink.data(), shortLink.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(tag) != std::string::npos);
    }

    // OBND is one 12-byte read.
    std::vector<std::uint8_t> shortBounds;
    put_tag(shortBounds, "OBND", std::vector<std::uint8_t>(8, 0));
    fields = decode_impact(shortBounds.data(), shortBounds.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);
}

TEST_CASE(impact_constructs_through_the_factory)
{
    register_impact_form();

    // The reference's own sizeof assertion for type 94.
    const auto* entry = reference_form_type(94);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x78u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryImpact"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "MODL", text("meshes\\effects\\factory.nif"));
    put_tag(payload, "DATA", data_block());
    put_tag(payload, "DODT", decal_block());
    put_tag(payload, "DNAM", form_id(0x000abcde));
    put_tag(payload, "SNAM", form_id(0x000abcdf));
    put_tag(payload, "NAM1", form_id(0x000abce0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(94, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 94u);

    auto* impact = static_cast<BGSImpactData*>(form);
    CHECK_EQ(impact->editor_id(), std::string("FactoryImpact"));
    CHECK_EQ(impact->model(), std::string("meshes\\effects\\factory.nif"));
    CHECK(impact->bounds().present);
    CHECK_EQ(impact->bounds().max[2], 6);
    CHECK(impact->has_data());
    CHECK_EQ(impact->data().effectDuration, 0.75f);
    CHECK_EQ(impact->data().angleThreshold, 22.5f);
    CHECK_EQ(impact->data().flags, kImpactFlagUseTextureSetDecalData);
    CHECK(impact->has_decal());
    CHECK_EQ(impact->decal().projectionDepth, 48.0f);
    CHECK_EQ(impact->decal().color, 0x11223344u);
    CHECK_EQ(impact->decal_texture_set(), 0x000abcdeu);
    CHECK_EQ(impact->impact_sound(), 0x000abcdfu);
    CHECK_EQ(impact->secondary_sound(), 0x000abce0u);

    // Registration is one per type.
    CHECK(!register_form_constructor(94, &construct_impact_record));
    form->~FormBase();
}

TEST_CASE(impact_factory_refuses_a_malformed_record)
{
    register_impact_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(94, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}

TEST_CASE(impact_init_resolves_ids_and_copies_texture_set_decal_data)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId textureId = 0x01001000u;
    constexpr FormId soundId = 0x01002000u;
    constexpr FormId impactId = 0x01003000u;

    TextureSetFields textureFields;
    textureFields.decal.projectionDepth = 72.0f;
    textureFields.decal.color = 0x12345678u;
    const auto textureHandle = registry.create(textureId, TESTextureSet::kFormType, 0, sizeof(TESTextureSet),
                                                &make_test_texture_set, &textureFields);
    const auto soundHandle = registry.create(soundId, TESSound::kFormType, 0, sizeof(TESSound), &make_test_sound,
                                              nullptr);
    ImpactFields fields;
    fields.data.flags = kImpactFlagUseTextureSetDecalData;
    fields.decalTextureSet = textureId;
    fields.impactSound = soundId;
    fields.secondarySound = soundId;
    fields.decal.projectionDepth = 1.0f;
    const auto impactHandle = registry.create(impactId, BGSImpactData::kFormType, 0, sizeof(BGSImpactData),
                                               &make_test_impact, &fields);
    CHECK(textureHandle != kInvalidHandle);
    CHECK(soundHandle != kInvalidHandle);
    CHECK(impactHandle != kInvalidHandle);

    auto* impact = registry.find_as<BGSImpactData>(impactId);
    const auto initialized = impact->init_item(registry);
    CHECK(initialized.error.empty());
    CHECK(initialized.copiedTextureSetDecal);
    CHECK(!initialized.usedDefaultDecal);
    CHECK_EQ(impact->decal().projectionDepth, 72.0f);
    CHECK_EQ(impact->decal().color, 0x12345678u);
    CHECK_EQ(impact->decal_texture_set(), textureId);
    CHECK_EQ(impact->impact_sound(), soundId);
    CHECK_EQ(impact->secondary_sound(), soundId);
    CHECK((impact->form_flags() & 0x8u) != 0);
    CHECK(registry.matches_index(impactHandle));

    const auto repeated = impact->init_item(registry);
    CHECK(repeated.alreadyInitialized);
    CHECK(registry.destroy(impactHandle));
    CHECK(registry.destroy(soundHandle));
    CHECK(registry.destroy(textureHandle));
}
TEST_CASE(impact_init_drops_wrong_type_links_and_uses_default_decal)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId wrongTypeId = 0x01001000u;
    constexpr FormId impactId = 0x01003000u;
    const auto wrongTypeHandle = registry.create(wrongTypeId, TESGrass::kFormType, 0, sizeof(TESGrass),
                                                   &make_test_grass, nullptr);
    ImpactFields fields;
    fields.data.flags = kImpactFlagUseTextureSetDecalData;
    fields.decalTextureSet = wrongTypeId;
    fields.impactSound = wrongTypeId;
    fields.secondarySound = 0x0100deadu;
    fields.decal.projectionDepth = 99.0f;
    const auto impactHandle = registry.create(impactId, BGSImpactData::kFormType, 0, sizeof(BGSImpactData),
                                               &make_test_impact, &fields);
    CHECK(wrongTypeHandle != kInvalidHandle);
    CHECK(impactHandle != kInvalidHandle);

    auto* impact = registry.find_as<BGSImpactData>(impactId);
    const auto initialized = impact->init_item(registry);
    CHECK(initialized.error.empty());
    CHECK(initialized.missingTextureSet);
    CHECK(initialized.missingImpactSound);
    CHECK(initialized.missingSecondarySound);
    CHECK(initialized.usedDefaultDecal);
    CHECK_EQ(impact->decal_texture_set(), 0u);
    CHECK_EQ(impact->impact_sound(), 0u);
    CHECK_EQ(impact->secondary_sound(), 0u);
    CHECK_EQ(impact->decal().projectionDepth, ImpactDecalData{}.projectionDepth);
    CHECK(registry.destroy(impactHandle));
    CHECK(registry.destroy(wrongTypeHandle));
}

TEST_CASE(impact_init_preserves_explicit_decal_data_without_texture_set_flag)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId textureId = 0x01001000u;
    constexpr FormId impactId = 0x01003000u;
    TextureSetFields textureFields;
    textureFields.decal.projectionDepth = 72.0f;
    const auto textureHandle = registry.create(textureId, TESTextureSet::kFormType, 0, sizeof(TESTextureSet),
                                                &make_test_texture_set, &textureFields);
    ImpactFields fields;
    fields.decalTextureSet = textureId;
    fields.decal.projectionDepth = 8.0f;
    const auto impactHandle = registry.create(impactId, BGSImpactData::kFormType, 0, sizeof(BGSImpactData),
                                               &make_test_impact, &fields);
    CHECK(textureHandle != kInvalidHandle);
    CHECK(impactHandle != kInvalidHandle);
    auto* impact = registry.find_as<BGSImpactData>(impactId);
    const auto initialized = impact->init_item(registry);
    CHECK(initialized.error.empty());
    CHECK(!initialized.copiedTextureSetDecal);
    CHECK_EQ(impact->decal().projectionDepth, 8.0f);
    CHECK(registry.destroy(impactHandle));
    CHECK(registry.destroy(textureHandle));
}
