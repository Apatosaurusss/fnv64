#include "form_factory.hpp"
#include "tes_effect_shader.hpp"
#include "test_support.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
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

// The 0x134-byte DATA block, written field by field at the reference offsets.
std::vector<std::uint8_t> data_block()
{
    std::vector<std::uint8_t> data(EfshData::kSize, 0);

    data[0x00] = static_cast<std::uint8_t>(0x0a); // flags
    data[0x01] = static_cast<std::uint8_t>(0x01); // layoutPadding1
    data[0x02] = static_cast<std::uint8_t>(0x02);
    data[0x03] = static_cast<std::uint8_t>(0x03);

    set_u32(data, 0x04, 2);  // texture blend source
    set_u32(data, 0x08, 3);  // texture blend operation
    set_u32(data, 0x0c, 4);  // texture z-test
    set_u32(data, 0x10, 0x11223344); // fill colour
    set_f32(data, 0x14, 1.25f);      // fill alpha fade-in

    set_f32(data, 0x34, 2.5f);       // edge exponent
    set_u32(data, 0x38, 0x55667788); // edge colour
    set_f32(data, 0x54, 0.75f);      // fill alpha full percent
    set_f32(data, 0x58, 0.25f);      // edge alpha full percent
    set_u32(data, 0x5c, 7);          // texture blend dest

    set_u32(data, 0x60, 8);  // particle blend source
    set_u32(data, 0x64, 9);  // particle blend operation
    set_u32(data, 0x68, 10); // particle z-test
    set_u32(data, 0x6c, 11); // particle blend dest
    set_f32(data, 0x7c, 0.5f);  // particle full
    set_f32(data, 0x80, 0.25f); // particle persistent
    set_f32(data, 0x84, 2.0f);  // particle lifetime

    set_f32(data, 0x94, 1.0f); // particle velocity x
    set_f32(data, 0x98, 2.0f); // y
    set_f32(data, 0x9c, 3.0f); // z
    set_f32(data, 0xa0, 4.0f); // particle acceleration x
    set_f32(data, 0xa4, 5.0f); // y
    set_f32(data, 0xa8, 6.0f); // z

    set_u32(data, 0xbc, 0x00010203); // particle colour 1
    set_u32(data, 0xc0, 0x00040506); // particle colour 2
    set_u32(data, 0xc4, 0x00070809); // particle colour 3
    set_f32(data, 0xc8, 0.1f);       // colour 1 alpha
    set_f32(data, 0xcc, 0.2f);       // colour 2 alpha
    set_f32(data, 0xd0, 0.3f);       // colour 3 alpha
    set_f32(data, 0xd4, 0.4f);       // colour 1 time
    set_f32(data, 0xd8, 0.5f);       // colour 2 time
    set_f32(data, 0xdc, 0.6f);       // colour 3 time

    set_u32(data, 0xf4, 0x0012abcd); // addon-models FormID
    set_f32(data, 0x100, 128.0f);    // alpha test start value
    set_u32(data, 0x10c, 0x000a0b0c); // alpha edge colour
    set_f32(data, 0x110, 9.5f);      // explosion speed
    set_u32(data, 0x114, 4);         // particle texture count X
    set_u32(data, 0x118, 2);         // particle texture count Y
    set_f32(data, 0x11c, 0.1f);      // addon fade-in time
    set_f32(data, 0x124, 4.0f);      // addon scale start
    set_f32(data, 0x130, 4.5f);      // addon scale-out time
    return data;
}
} // namespace

TEST_CASE(effect_shader_data_block_is_0x134_bytes)
{
    // FNV EFSH DATA is 308 bytes, not the later 0x1d8 / 472-byte block.
    CHECK_EQ(sizeof(EfshData), 0x134u);
    CHECK_EQ(EfshData::kSize, 0x134u);

    // Representative offsets: front padding, fill/edge colours, blend modes, vectors, addon FormID and the tail.
    CHECK_EQ(offsetof(EfshData, flags), 0x00u);
    CHECK_EQ(offsetof(EfshData, textureBlendModeSource), 0x04u);
    CHECK_EQ(offsetof(EfshData, fillColor), 0x10u);
    CHECK_EQ(offsetof(EfshData, edgeColor), 0x38u);
    CHECK_EQ(offsetof(EfshData, textureBlendModeDest), 0x5cu);
    CHECK_EQ(offsetof(EfshData, particleBlendModeDest), 0x6cu);
    CHECK_EQ(offsetof(EfshData, particleVelocity), 0x94u);
    CHECK_EQ(offsetof(EfshData, particleColor1), 0xbcu);
    CHECK_EQ(offsetof(EfshData, addonModels), 0xf4u);
    CHECK_EQ(offsetof(EfshData, particleTextureCountY), 0x118u);
    CHECK_EQ(offsetof(EfshData, addOnScaleOutTime), 0x130u);
}

TEST_CASE(decode_effect_shader_reads_the_data_block)
{
    auto data = data_block();
    // Exactly the reference 0x134 bytes. An oversized chunk follows GetChunkData's N-1 copy with a zero terminator,
    // which is covered by the decoder comment rather than by this field test.

    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));
    put_tag(payload, "EDID", text("FXTest"));
    put_tag(payload, "DATA", data);

    const auto fields = decode_effect_shader(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("FXTest"));

    CHECK_EQ(fields.data.flags, 0x0au);
    CHECK_EQ(fields.data.flagsPadding[0], 0x01u);
    CHECK_EQ(fields.data.flagsPadding[1], 0x02u);
    CHECK_EQ(fields.data.flagsPadding[2], 0x03u);

    CHECK_EQ(fields.data.textureBlendModeSource, 2);
    CHECK_EQ(fields.data.textureBlendOperation, 3);
    CHECK_EQ(fields.data.textureZTestFunction, 4);
    CHECK_EQ(fields.data.fillColor, 0x11223344u);
    CHECK_EQ(fields.data.fillAlphaFadeInTime, 1.25f);
    CHECK_EQ(fields.data.edgeExponentValue, 2.5f);
    CHECK_EQ(fields.data.edgeColor, 0x55667788u);
    CHECK_EQ(fields.data.fillAlphaFullPercent, 0.75f);
    CHECK_EQ(fields.data.edgeAlphaFullPercent, 0.25f);

    CHECK_EQ(fields.data.particleBlendModeSource, 8);
    CHECK_EQ(fields.data.particleBlendOperation, 9);
    CHECK_EQ(fields.data.particleZTestFunction, 10);
    CHECK_EQ(fields.data.particleBlendModeDest, 11);
    CHECK_EQ(fields.data.particleFull, 0.5f);
    CHECK_EQ(fields.data.particlePersistent, 0.25f);
    CHECK_EQ(fields.data.particleLifetime, 2.0f);

    CHECK_EQ(fields.data.particleVelocity[0], 1.0f);
    CHECK_EQ(fields.data.particleVelocity[1], 2.0f);
    CHECK_EQ(fields.data.particleVelocity[2], 3.0f);
    CHECK_EQ(fields.data.particleAcceleration[0], 4.0f);
    CHECK_EQ(fields.data.particleAcceleration[1], 5.0f);
    CHECK_EQ(fields.data.particleAcceleration[2], 6.0f);

    CHECK_EQ(fields.data.particleColor1, 0x00010203u);
    CHECK_EQ(fields.data.particleColor2, 0x00040506u);
    CHECK_EQ(fields.data.particleColor3, 0x00070809u);
    CHECK_EQ(fields.data.particleColor1Alpha, 0.1f);
    CHECK_EQ(fields.data.particleColor2Alpha, 0.2f);
    CHECK_EQ(fields.data.particleColor3Alpha, 0.3f);
    CHECK_EQ(fields.data.particleColor1Time, 0.4f);
    CHECK_EQ(fields.data.particleColor2Time, 0.5f);
    CHECK_EQ(fields.data.particleColor3Time, 0.6f);

    CHECK_EQ(fields.data.addonModels, 0x0012abcdu);
    CHECK_EQ(fields.data.alphaTestStartValue, 128.0f);
    CHECK_EQ(fields.data.alphaEdgeColor, 0x000a0b0cu);
    CHECK_EQ(fields.data.explosionSpeed, 9.5f);
    CHECK_EQ(fields.data.particleTextureCountX, 4u);
    CHECK_EQ(fields.data.particleTextureCountY, 2u);
    CHECK_EQ(fields.data.addOnFadeInTime, 0.1f);
    CHECK_EQ(fields.data.addOnScaleStart, 4.0f);
    CHECK_EQ(fields.data.addOnScaleOutTime, 4.5f);
}

TEST_CASE(decode_effect_shader_texture_tags_keep_reference_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FXTextures"));
    put_tag(payload, "ICON", text("\\textures\\fx\\fill.dds"));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(3, 0));
    put_tag(payload, "ICO2", text("textures\\fx\\particle.dds"));
    put_tag(payload, "NAM7", text("textures\\fx\\holes.dds"));

    const auto fields = decode_effect_shader(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("FXTextures"));
    // ICON -> TextureShaderTexture (fill), ICO2 -> ParticleShaderTexture, NAM7 -> BlockOutTexture.
    CHECK_EQ(fields.textureShaderTexture, std::string("textures\\fx\\fill.dds")); // leading backslash stripped
    CHECK_EQ(fields.particleShaderTexture, std::string("textures\\fx\\particle.dds"));
    CHECK_EQ(fields.blockOutTexture, std::string("textures\\fx\\holes.dds"));
}

TEST_CASE(decode_effect_shader_skips_later_format_tags)
{
    // Skyrim/FO4-style DNAM, INAM and NAM0..NAM3 tags are not in the FNV switch and must not replace DATA or the
    // ICON/ICO2/NAM7 textures. This guards against reading the later 0x1d8-byte block by mistake.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FXLaterTags"));
    put_tag(payload, "DNAM", std::vector<std::uint8_t>(0x1d8, 0x11));
    put_tag(payload, "INAM", std::vector<std::uint8_t>(4, 0x22));
    put_tag(payload, "NAM0", std::vector<std::uint8_t>(12, 0x33));
    put_tag(payload, "MODL", text("fx\\later.nif"));
    put_tag(payload, "DATA", data_block());

    const auto fields = decode_effect_shader(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("FXLaterTags"));
    CHECK(fields.textureShaderTexture.empty());
    CHECK(fields.particleShaderTexture.empty());
    CHECK(fields.blockOutTexture.empty());
    CHECK_EQ(fields.data.fillColor, 0x11223344u);
    CHECK_EQ(fields.data.addonModels, 0x0012abcdu);
}

TEST_CASE(decode_effect_shader_defaults_match_initialize)
{
    // No DATA: EffectShaderData::Initialize's values stay in place (the reference copies no bytes at all).
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FXDefaults"));

    const auto fields = decode_effect_shader(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.flags, 0u);
    CHECK_EQ(fields.data.textureBlendModeSource, 5);
    CHECK_EQ(fields.data.textureBlendOperation, 1);
    CHECK_EQ(fields.data.textureZTestFunction, 3);
    CHECK_EQ(fields.data.fillAlphaPulseFrequency, 1.0f);
    CHECK_EQ(fields.data.edgeExponentValue, 1.0f);
    CHECK_EQ(fields.data.textureBlendModeDest, 6);
    CHECK_EQ(fields.data.fillAlphaFullPercent, 1.0f);
    CHECK_EQ(fields.data.edgeAlphaFullPercent, 1.0f);
    CHECK_EQ(fields.data.particleBlendModeSource, 5);
    CHECK_EQ(fields.data.particleBlendOperation, 1);
    CHECK_EQ(fields.data.particleZTestFunction, 4);
    CHECK_EQ(fields.data.particleBlendModeDest, 6);
    CHECK_EQ(fields.data.particleFull, 1.0f);
    CHECK_EQ(fields.data.particlePersistent, 1.0f);
    CHECK_EQ(fields.data.particleLifetime, 1.0f);
    CHECK_EQ(fields.data.particleScale1, 1.0f);
    CHECK_EQ(fields.data.particleScale2, 1.0f);
    CHECK_EQ(fields.data.particleColor1, 0x00ffffffu);
    CHECK_EQ(fields.data.particleColor2, 0x00ffffffu);
    CHECK_EQ(fields.data.particleColor3, 0x00ffffffu);
    CHECK_EQ(fields.data.particleColor1Alpha, 1.0f);
    CHECK_EQ(fields.data.particleColor2Time, 0.5f);
    CHECK_EQ(fields.data.particleColor3Time, 1.0f);
    CHECK_EQ(fields.data.addonModels, 0u);
    CHECK_EQ(fields.data.alphaTestEndTime, 10.0f);
    CHECK_EQ(fields.data.alphaTestStartValue, 255.0f);
    CHECK_EQ(fields.data.alphaEdgeColor, 0x00ffffffu);
    CHECK_EQ(fields.data.particleTextureCountX, 1u);
    CHECK_EQ(fields.data.particleTextureCountY, 1u);
    CHECK_EQ(fields.data.addOnFadeInTime, 1.0f);
    CHECK_EQ(fields.data.addOnScaleOutTime, 1.0f);

    TESEffectShader fresh;
    CHECK_EQ(fresh.form_type(), 79u);
    CHECK(fresh.editor_id().empty());
    CHECK(fresh.texture_shader_texture().empty());
    CHECK_EQ(fresh.data().textureBlendModeDest, 6);
    CHECK_EQ(fresh.data().particleColor1, 0x00ffffffu);
    CHECK_EQ(fresh.addon_models(), 0u);
}

TEST_CASE(decode_effect_shader_keeps_initialize_defaults_on_short_data)
{
    // A 0x11c-byte chunk covers everything up to the add-on tail; the reference copies it over a member that
    // Initialize has already seeded, so the tail keeps 1.0 rather than zero.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(0x11c, 0x11));

    auto fields = decode_effect_shader(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.flags, 0x11u);              // first byte of the block
    CHECK_EQ(fields.data.addOnFadeInTime, 1.0f);     // +0x11c, not written by the chunk
    CHECK_EQ(fields.data.addOnScaleOutTime, 1.0f);   // +0x130
}

TEST_CASE(effect_shader_constructs_through_the_factory)
{
    register_effect_shader_form();

    // The reference's own sizeof assertion for type 79.
    const auto* entry = reference_form_type(79);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x170u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryEffectShader"));
    put_tag(payload, "ICON", text("textures\\fx\\fill.dds"));
    put_tag(payload, "ICO2", text("textures\\fx\\particle.dds"));
    put_tag(payload, "NAM7", text("textures\\fx\\holes.dds"));
    put_tag(payload, "DATA", data_block());

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(79, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 79u);

    auto* efsh = static_cast<TESEffectShader*>(form);
    CHECK_EQ(efsh->editor_id(), std::string("FactoryEffectShader"));
    CHECK_EQ(efsh->texture_shader_texture(), std::string("textures\\fx\\fill.dds"));
    CHECK_EQ(efsh->particle_shader_texture(), std::string("textures\\fx\\particle.dds"));
    CHECK_EQ(efsh->block_out_texture(), std::string("textures\\fx\\holes.dds"));
    CHECK_EQ(efsh->data().fillColor, 0x11223344u);
    CHECK_EQ(efsh->data().particleColor2, 0x00040506u);
    CHECK_EQ(efsh->data().particleTextureCountY, 2u);
    CHECK_EQ(efsh->addon_models(), 0x0012abcdu);

    // Registration is one per type.
    CHECK(!register_form_constructor(79, &construct_effect_shader_record));
    form->~FormBase();
}

TEST_CASE(effect_shader_factory_refuses_a_malformed_record)
{
    register_effect_shader_form();
    // A subrecord header that declares 0x130 bytes but supplies one is broken framing, not a short chunk.
    std::vector<std::uint8_t> payload{'D', 'A', 'T', 'A', 0x30, 0x01, 0x00};

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(79, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
