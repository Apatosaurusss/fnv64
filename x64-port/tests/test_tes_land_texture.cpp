#include "form_factory.hpp"
#include "form_registry.hpp"
#include "tes_grass.hpp"
#include "tes_land_texture.hpp"
#include "tes_texture_set.hpp"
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

std::vector<std::uint8_t> form_id_bytes(std::uint32_t value)
{
    std::vector<std::uint8_t> out;
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
    return out;
}

FormBase* make_test_grass(void* memory, void*)
{
    return new (memory) TESGrass();
}

FormBase* make_test_texture_set(void* memory, void*)
{
    return new (memory) TESTextureSet();
}

struct LandTextureJob
{
    LandTextureFields fields;
};

FormBase* make_test_land_texture(void* memory, void* user)
{
    auto* job = static_cast<LandTextureJob*>(user);
    return new (memory) TESLandTexture(std::move(job->fields));
}
} // namespace

TEST_CASE(decode_land_texture_reads_record_fields)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyLandTexture"));
    // TNAM is a 4-byte BGSTextureSet FormID. The extra bytes check the reader's truncation to its width.
    put_tag(payload, "TNAM", std::vector<std::uint8_t>{0x78, 0x56, 0x34, 0x12, 0xaa, 0xbb});
    // HNAM is the three-byte material/havok block; bytes past the third belong to nothing.
    put_tag(payload, "HNAM", std::vector<std::uint8_t>{0x01, 0x14, 0x0f, 0x63, 0x63});
    put_tag(payload, "SNAM", std::vector<std::uint8_t>{0x22, 0x99, 0x99});
    put_tag(payload, "GNAM", form_id_bytes(0x00332211u));
    put_tag(payload, "GNAM", form_id_bytes(0x00443322u));

    const auto fields = decode_land_texture(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyLandTexture"));
    CHECK_EQ(fields.textureSet, 0x12345678u);
    CHECK_EQ(fields.havok.parameter1, 0x01u);
    CHECK_EQ(fields.havok.parameter2, 0x14u);
    CHECK_EQ(fields.havok.parameter3, 0x0fu);
    CHECK_EQ(fields.specularExponent, 0x22u);
    CHECK_EQ(fields.grass.size(), 2u);
    CHECK_EQ(fields.grass[0], 0x00332211u);
    CHECK_EQ(fields.grass[1], 0x00443322u);
}

TEST_CASE(land_texture_defaults_match_reset_form_data)
{
    const auto fields = decode_land_texture(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK_EQ(fields.textureSet, 0u);
    CHECK_EQ(fields.havok.parameter1, 2u);
    CHECK_EQ(fields.havok.parameter2, 30u);
    CHECK_EQ(fields.havok.parameter3, 30u);
    CHECK_EQ(fields.specularExponent, 30u);
    CHECK(fields.grass.empty());

    TESLandTexture form;
    CHECK_EQ(form.form_type(), 18u);
    CHECK(form.editor_id().empty());
    CHECK_EQ(form.texture_set(), 0u);
    CHECK_EQ(form.havok().parameter1, 2u);
    CHECK_EQ(form.havok().parameter2, 30u);
    CHECK_EQ(form.havok().parameter3, 30u);
    CHECK_EQ(form.specular_exponent(), 30u);
    CHECK(form.grass().empty());
}

TEST_CASE(decode_land_texture_keeps_seeded_defaults_on_short_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ShortChunks"));
    // TNAM goes through a zeroed local, so only the two present bytes survive.
    put_tag(payload, "TNAM", std::vector<std::uint8_t>{0x34, 0x12});
    // HNAM is read into the live member seeded with 2, 30, 30: one byte overwrites parameter1 only.
    put_tag(payload, "HNAM", std::vector<std::uint8_t>{0x07});
    // An empty SNAM writes nothing, leaving the ResetFormData default of 30.
    put_tag(payload, "SNAM", {});
    // A short GNAM is zero-filled to 0x00000001 and appended; a zero result is dropped.
    put_tag(payload, "GNAM", std::vector<std::uint8_t>{0x01, 0x00});
    put_tag(payload, "GNAM", std::vector<std::uint8_t>{0x00, 0x00});
    // OBND has no destination in the 0x28-byte layout; a short one is read harmlessly and stored nowhere.
    put_tag(payload, "OBND", std::vector<std::uint8_t>(6, 0x5a));

    const auto fields = decode_land_texture(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("ShortChunks"));
    CHECK_EQ(fields.textureSet, 0x00001234u);
    CHECK_EQ(fields.havok.parameter1, 0x07u);
    CHECK_EQ(fields.havok.parameter2, 30u);
    CHECK_EQ(fields.havok.parameter3, 30u);
    CHECK_EQ(fields.specularExponent, 30u);
    CHECK_EQ(fields.grass.size(), 1u);
    CHECK_EQ(fields.grass[0], 1u);

    // Zero-byte HNAM/GNAM: every seeded value survives and no grass entry is added.
    std::vector<std::uint8_t> empty_blocks;
    put_tag(empty_blocks, "HNAM", {});
    put_tag(empty_blocks, "GNAM", {});
    const auto untouched = decode_land_texture(empty_blocks.data(), empty_blocks.size());
    CHECK(untouched.error.empty());
    CHECK_EQ(untouched.havok.parameter1, 2u);
    CHECK_EQ(untouched.havok.parameter2, 30u);
    CHECK_EQ(untouched.havok.parameter3, 30u);
    CHECK(untouched.grass.empty());
}

TEST_CASE(decode_land_texture_caps_editor_id_at_0x200)
{
    // GetChunkData(editorID, 0x200) keeps 511 characters and forces byte 0x1ff to NUL; the chunk's own terminator
    // is never reached.
    std::vector<std::uint8_t> editorId(600, 'A');
    editorId.push_back(0);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", editorId);

    const auto fields = decode_land_texture(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId.size(), TESLandTexture::kEditorIdLimit - 1);
    CHECK_EQ(fields.editorId.front(), 'A');
    CHECK_EQ(fields.editorId.back(), 'A');
}

TEST_CASE(decode_land_texture_skips_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("SkipUnknown"));
    // MNAM is not in Load's switch, so it must not touch the texture set or the grass list.
    put_tag(payload, "MNAM", form_id_bytes(0x0000dead));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "TNAM", form_id_bytes(0x0000beef));
    put_tag(payload, "SNAM", std::vector<std::uint8_t>{0x10});
    put_tag(payload, "NAM0", std::vector<std::uint8_t>(4, 0xbb));

    const auto fields = decode_land_texture(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("SkipUnknown"));
    CHECK_EQ(fields.textureSet, 0x0000beefu);
    CHECK_EQ(fields.specularExponent, 0x10u);
    CHECK(fields.grass.empty());
}

TEST_CASE(decode_land_texture_rejects_broken_framing)
{
    // A tag with no size word: the shared walk cannot frame the subrecord.
    std::vector<std::uint8_t> truncatedHeader{'T', 'N', 'A', 'M'};
    const auto headerFields = decode_land_texture(truncatedHeader.data(), truncatedHeader.size());
    CHECK(!headerFields.error.empty());

    // A size word that runs past the payload.
    std::vector<std::uint8_t> oversized{'H', 'N', 'A', 'M', 0x04, 0x00, 0x01, 0x02};
    const auto oversizedFields = decode_land_texture(oversized.data(), oversized.size());
    CHECK(!oversizedFields.error.empty());
}

TEST_CASE(land_texture_constructs_through_the_factory)
{
    register_land_texture_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryLandTexture"));
    put_tag(payload, "TNAM", form_id_bytes(0x11223344u));
    put_tag(payload, "HNAM", std::vector<std::uint8_t>{0x03, 0x14, 0x0a});
    put_tag(payload, "SNAM", std::vector<std::uint8_t>{0x2a});
    put_tag(payload, "GNAM", form_id_bytes(0x00000005u));
    put_tag(payload, "GNAM", form_id_bytes(0));
    put_tag(payload, "GNAM", form_id_bytes(0x00000006u));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(18, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 18u);

    auto* landTexture = static_cast<TESLandTexture*>(form);
    CHECK_EQ(landTexture->editor_id(), std::string("FactoryLandTexture"));
    CHECK_EQ(landTexture->texture_set(), 0x11223344u);
    CHECK_EQ(landTexture->havok().parameter1, 0x03u);
    CHECK_EQ(landTexture->havok().parameter2, 0x14u);
    CHECK_EQ(landTexture->havok().parameter3, 0x0au);
    CHECK_EQ(landTexture->specular_exponent(), 0x2au);
    CHECK_EQ(landTexture->grass().size(), 2u);
    CHECK_EQ(landTexture->grass()[0], 5u);
    CHECK_EQ(landTexture->grass()[1], 6u);
    form->~FormBase();
}

TEST_CASE(land_texture_factory_refuses_a_malformed_record)
{
    register_land_texture_form();

    std::vector<std::uint8_t> payload{'G', 'N', 'A', 'M'};

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(18, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}

TEST_CASE(land_texture_init_resolves_form_ids_without_pointer_casts)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId textureSetId = 0x01000100u;
    constexpr FormId grassId = 0x01000200u;
    constexpr FormId landTextureId = 0x01000300u;

    const auto textureHandle = registry.create(textureSetId, TESTextureSet::kFormType, 0,
                                                sizeof(TESTextureSet), &make_test_texture_set, nullptr);
    const auto grassHandle = registry.create(grassId, TESGrass::kFormType, 0, sizeof(TESGrass), &make_test_grass,
                                              nullptr);
    CHECK(textureHandle != kInvalidHandle);
    CHECK(grassHandle != kInvalidHandle);

    LandTextureJob job;
    job.fields.textureSet = textureSetId;
    job.fields.grass = {grassId, 0x0100ffffu, grassId};
    const auto landHandle = registry.create(landTextureId, TESLandTexture::kFormType, 0,
                                             sizeof(TESLandTexture), &make_test_land_texture, &job);
    CHECK(landHandle != kInvalidHandle);

    auto* landTexture = registry.find_as<TESLandTexture>(landTextureId);
    auto* textureSet = registry.find_as<TESTextureSet>(textureSetId);
    CHECK(landTexture != nullptr);
    CHECK(textureSet != nullptr);
    const auto initialized = landTexture->init_item(registry);
    CHECK(initialized.error.empty());
    CHECK_EQ(initialized.removedGrass, 1u);
    CHECK(!initialized.missingTextureSet);
    CHECK_EQ(landTexture->grass().size(), 2u);
    CHECK_EQ(landTexture->grass()[0], grassId);
    CHECK_EQ(landTexture->grass()[1], grassId);
    CHECK_EQ(landTexture->texture_set(), textureSetId);
    CHECK(!textureSet->has_specular());
    CHECK((landTexture->form_flags() & 0x8u) != 0);
    CHECK(registry.matches_index(landHandle));

    const auto repeated = landTexture->init_item(registry);
    CHECK(repeated.alreadyInitialized);
    CHECK_EQ(repeated.removedGrass, 0u);

    CHECK(registry.destroy(landHandle));
    CHECK(registry.destroy(grassHandle));
    CHECK(registry.destroy(textureHandle));
}

TEST_CASE(land_texture_init_clears_wrong_type_texture_set_reference)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId wrongTypeId = 0x01000100u;
    constexpr FormId landTextureId = 0x01000300u;
    const auto wrongType = registry.create(wrongTypeId, TESGrass::kFormType, 0, sizeof(TESGrass), &make_test_grass,
                                             nullptr);
    LandTextureJob job;
    job.fields.textureSet = wrongTypeId;
    const auto landHandle = registry.create(landTextureId, TESLandTexture::kFormType, 0,
                                             sizeof(TESLandTexture), &make_test_land_texture, &job);
    CHECK(wrongType != kInvalidHandle);
    CHECK(landHandle != kInvalidHandle);
    auto* landTexture = registry.find_as<TESLandTexture>(landTextureId);
    const auto initialized = landTexture->init_item(registry);
    CHECK(initialized.error.empty());
    CHECK(initialized.missingTextureSet);
    CHECK_EQ(landTexture->texture_set(), 0u);
    CHECK(registry.destroy(landHandle));
    CHECK(registry.destroy(wrongType));
}
