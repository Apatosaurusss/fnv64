#include "tes_effect_shader.hpp"

#include <array>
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

// The reference reaches its floats through unaligned 32-bit loads, so the bit pattern is copied rather than aliased.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Chunk consumers take a C string: the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// TESTexture::ReadTextureData (0x0048e3d0) strips one leading backslash after reading the chunk; an empty chunk
// clears the path. Keeping the strip here makes a dumped ICON/ICO2/NAM7 match the reference's stored path.
std::string read_texture_path(const std::uint8_t* data, std::size_t size)
{
    std::string path = read_c_string(data, size);
    if (!path.empty() && path.front() == '\\')
        path.erase(0, 1);
    return path;
}

// Decodes the 0x134-byte DATA block field by field at the offsets documented in the header.
EfshData decode_data(const std::uint8_t* data) noexcept
{
    EfshData result;
    result.flags = data[0x00];
    result.flagsPadding[0] = data[0x01];
    result.flagsPadding[1] = data[0x02];
    result.flagsPadding[2] = data[0x03];

    result.textureBlendModeSource = read_i32(data + 0x04);
    result.textureBlendOperation = read_i32(data + 0x08);
    result.textureZTestFunction = read_i32(data + 0x0c);
    result.fillColor = read_u32(data + 0x10);
    result.fillAlphaFadeInTime = read_f32(data + 0x14);
    result.fillAlphaFullTime = read_f32(data + 0x18);
    result.fillAlphaFadeOutTime = read_f32(data + 0x1c);
    result.fillAlphaPersistentPercent = read_f32(data + 0x20);
    result.fillAlphaPulseAmplitude = read_f32(data + 0x24);
    result.fillAlphaPulseFrequency = read_f32(data + 0x28);
    result.fillTextureUAnimSpeed = read_f32(data + 0x2c);
    result.fillTextureVAnimSpeed = read_f32(data + 0x30);

    result.edgeExponentValue = read_f32(data + 0x34);
    result.edgeColor = read_u32(data + 0x38);
    result.edgeAlphaFadeInTime = read_f32(data + 0x3c);
    result.edgeAlphaFullTime = read_f32(data + 0x40);
    result.edgeAlphaFadeOutTime = read_f32(data + 0x44);
    result.edgeAlphaPersistentPercent = read_f32(data + 0x48);
    result.edgeAlphaPulseAmplitude = read_f32(data + 0x4c);
    result.edgeAlphaPulseFrequency = read_f32(data + 0x50);

    result.fillAlphaFullPercent = read_f32(data + 0x54);
    result.edgeAlphaFullPercent = read_f32(data + 0x58);
    result.textureBlendModeDest = read_i32(data + 0x5c);

    result.particleBlendModeSource = read_i32(data + 0x60);
    result.particleBlendOperation = read_i32(data + 0x64);
    result.particleZTestFunction = read_i32(data + 0x68);
    result.particleBlendModeDest = read_i32(data + 0x6c);
    result.particleFadeInTime = read_f32(data + 0x70);
    result.particleFullTime = read_f32(data + 0x74);
    result.particleFadeOutTime = read_f32(data + 0x78);
    result.particleFull = read_f32(data + 0x7c);
    result.particlePersistent = read_f32(data + 0x80);
    result.particleLifetime = read_f32(data + 0x84);
    result.particleLifeVar = read_f32(data + 0x88);
    result.particleNormalSpeed = read_f32(data + 0x8c);
    result.particleNormalAcc = read_f32(data + 0x90);

    for (std::size_t axis = 0; axis < result.particleVelocity.size(); ++axis)
        result.particleVelocity[axis] = read_f32(data + 0x94 + axis * 4);
    for (std::size_t axis = 0; axis < result.particleAcceleration.size(); ++axis)
        result.particleAcceleration[axis] = read_f32(data + 0xa0 + axis * 4);

    result.particleScale1 = read_f32(data + 0xac);
    result.particleScale2 = read_f32(data + 0xb0);
    result.particleScale1Time = read_f32(data + 0xb4);
    result.particleScale2Time = read_f32(data + 0xb8);

    result.particleColor1 = read_u32(data + 0xbc);
    result.particleColor2 = read_u32(data + 0xc0);
    result.particleColor3 = read_u32(data + 0xc4);
    result.particleColor1Alpha = read_f32(data + 0xc8);
    result.particleColor2Alpha = read_f32(data + 0xcc);
    result.particleColor3Alpha = read_f32(data + 0xd0);
    result.particleColor1Time = read_f32(data + 0xd4);
    result.particleColor2Time = read_f32(data + 0xd8);
    result.particleColor3Time = read_f32(data + 0xdc);

    result.particleNormalSpeedVar = read_f32(data + 0xe0);
    result.particleRotate = read_f32(data + 0xe4);
    result.particleRotateVar = read_f32(data + 0xe8);
    result.particleRotateSpeed = read_f32(data + 0xec);
    result.particleRotateSpeedVar = read_f32(data + 0xf0);

    result.addonModels = read_u32(data + 0xf4);

    result.alphaTestStartTime = read_f32(data + 0xf8);
    result.alphaTestEndTime = read_f32(data + 0xfc);
    result.alphaTestStartValue = read_f32(data + 0x100);
    result.alphaTestEndValue = read_f32(data + 0x104);
    result.alphaEdgeWidth = read_f32(data + 0x108);
    result.alphaEdgeColor = read_u32(data + 0x10c);
    result.explosionSpeed = read_f32(data + 0x110);

    result.particleTextureCountX = read_u32(data + 0x114);
    result.particleTextureCountY = read_u32(data + 0x118);

    result.addOnFadeInTime = read_f32(data + 0x11c);
    result.addOnFadeOutTime = read_f32(data + 0x120);
    result.addOnScaleStart = read_f32(data + 0x124);
    result.addOnScaleEnd = read_f32(data + 0x128);
    result.addOnScaleInTime = read_f32(data + 0x12c);
    result.addOnScaleOutTime = read_f32(data + 0x130);
    return result;
}
} // namespace

TESEffectShader::TESEffectShader(EffectShaderFields fields)
    : editorId_(std::move(fields.editorId)), textureShaderTexture_(std::move(fields.textureShaderTexture)),
      particleShaderTexture_(std::move(fields.particleShaderTexture)), blockOutTexture_(std::move(fields.blockOutTexture)),
      data_(fields.data)
{
    set_form_type(kFormType);
}

EffectShaderFields decode_effect_shader(const std::uint8_t* payload, std::size_t size)
{
    EffectShaderFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ICON")
        {
            result.textureShaderTexture = read_texture_path(data, field.payloadSize);
        }
        else if (tag == "ICO2")
        {
            result.particleShaderTexture = read_texture_path(data, field.payloadSize);
        }
        else if (tag == "NAM7")
        {
            result.blockOutTexture = read_texture_path(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Load passes sizeof(EffectShaderData) = 0x134 to ReadTypedData over a member that Initialize has already
            // seeded, so a short chunk keeps those defaults. Retail records carry 224 to 308 bytes. An oversized chunk
            // follows GetChunkData: copy 0x133 bytes and zero the last one.
            EfshData defaults;
            static_assert(sizeof(EfshData) == EfshData::kSize, "EfshData must be the 308-byte wire image");
            std::array<std::uint8_t, EfshData::kSize> block{};
            std::memcpy(block.data(), &defaults, block.size());
            const std::size_t copied = field.payloadSize <= block.size() ? field.payloadSize : block.size() - 1;
            std::memcpy(block.data(), data, copied);
            if (field.payloadSize > block.size())
                block.back() = 0;   // GetChunkData zeroes pdata[maxSize-1] before copying maxSize-1 bytes
            result.data = decode_data(block.data());
        }
        // OBND belongs to TESForm::readOBNDSubRecord and has no TESEffectShader member; everything else is ignored,
        // as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_effect_shader_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_effect_shader(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESEffectShader(std::move(fields));
}

void register_effect_shader_form()
{
    register_form_constructor(TESEffectShader::kFormType, sizeof(TESEffectShader), &construct_effect_shader_record);
}
