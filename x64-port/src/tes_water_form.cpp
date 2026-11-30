#include "tes_water_form.hpp"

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

float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value;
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

bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("WATR ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}

void read_colour(const std::uint8_t* data, WaterColour& out) noexcept
{
    out.red = data[0];
    out.green = data[1];
    out.blue = data[2];
    out.alpha = data[3];
}

// WaterShaderSettings / the 196-byte DATA and DNAM payload, in file order. The three padding bytes after
// m_ucSplatterMode are not stored; they are skipped by using absolute offsets.
// WaterShaderSettings::Initialize writes these into the live member; a short DATA/DNAM chunk must keep them, so the
// decode buffer starts from the same defaults instead of zeroes.
void seed_water_block(std::uint8_t* block) noexcept
{
    const WaterData defaults;
    static_assert(sizeof(WaterData) == WaterData::kWireSize, "WaterData must be the 196-byte wire image");
    std::memcpy(block, &defaults, sizeof(defaults));
}

WaterData read_water_data(const std::uint8_t* data) noexcept{
    WaterData out;
    out.unknown0 = read_f32(data + 0x00);
    out.unknown1 = read_f32(data + 0x04);
    out.unknown2 = read_f32(data + 0x08);
    out.unknown3 = read_f32(data + 0x0c);
    out.sunPower = read_f32(data + 0x10);
    out.reflectivityAmount = read_f32(data + 0x14);
    out.fresnelAmount = read_f32(data + 0x18);
    out.unused4 = read_f32(data + 0x1c);
    out.aboveWaterFogNear = read_f32(data + 0x20);
    out.aboveWaterFogFar = read_f32(data + 0x24);
    read_colour(data + 0x28, out.shallowColour);
    read_colour(data + 0x2c, out.deepColour);
    read_colour(data + 0x30, out.reflectionColour);
    out.splatterMode = data[0x34];
    out.rainForce = read_f32(data + 0x38);
    out.rainVelocity = read_f32(data + 0x3c);
    out.rainFalloff = read_f32(data + 0x40);
    out.rainDampner = read_f32(data + 0x44);
    out.displacementStartingSize = read_f32(data + 0x48);
    out.displacementForce = read_f32(data + 0x4c);
    out.displacementVelocity = read_f32(data + 0x50);
    out.displacementFalloff = read_f32(data + 0x54);
    out.displacementDampner = read_f32(data + 0x58);
    out.rainStartingSize = read_f32(data + 0x5c);
    out.normalsNoiseScale = read_f32(data + 0x60);
    out.layer1WindDirection = read_f32(data + 0x64);
    out.layer2WindDirection = read_f32(data + 0x68);
    out.layer3WindDirection = read_f32(data + 0x6c);
    out.layer1WindSpeed = read_f32(data + 0x70);
    out.layer2WindSpeed = read_f32(data + 0x74);
    out.layer3WindSpeed = read_f32(data + 0x78);
    out.normalsDepthFalloffStart = read_f32(data + 0x7c);
    out.normalsDepthFalloffEnd = read_f32(data + 0x80);
    out.aboveWaterFogAmount = read_f32(data + 0x84);
    out.normalsUvScale = read_f32(data + 0x88);
    out.underwaterFogAmount = read_f32(data + 0x8c);
    out.underwaterFogNear = read_f32(data + 0x90);
    out.underwaterFogFar = read_f32(data + 0x94);
    out.distortionAmount = read_f32(data + 0x98);
    out.shininess = read_f32(data + 0x9c);
    out.reflectionHdrMultiplier = read_f32(data + 0xa0);
    out.lightRadius = read_f32(data + 0xa4);
    out.lightBrightness = read_f32(data + 0xa8);
    out.layer1UvScale = read_f32(data + 0xac);
    out.layer2UvScale = read_f32(data + 0xb0);
    out.layer3UvScale = read_f32(data + 0xb4);
    out.layer1AmplitudeScale = read_f32(data + 0xb8);
    out.layer2AmplitudeScale = read_f32(data + 0xbc);
    out.layer3AmplitudeScale = read_f32(data + 0xc0);
    return out;
}
} // namespace

float TESWaterForm::opacity_ratio() const noexcept
{
    return static_cast<float>(opacity_) / 100.0f;
}

TESWaterForm::TESWaterForm(WaterFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      noiseMap_(std::move(fields.noiseMap)), opacity_(fields.opacity), flags_(fields.flags),
      material_(std::move(fields.material)), sound_(fields.sound), actorEffect_(fields.actorEffect),
      data_(fields.data), relatedWaters_(fields.relatedWaters)
{
    set_form_type(kFormType);
}

WaterFields decode_water(const std::uint8_t* payload, std::size_t size)
{
    WaterFields result;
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
        else if (tag == "OBND")
        {
            // LoadBoundData (0x0050e810) reads 12 bytes unconditionally; a shorter chunk is malformed.
            if (field.payloadSize < 12)
            {
                result.error = "WATR OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // 0x0057ef80 reads the 196-byte WaterShaderSettings block, but a 2-byte chunk is the older attack-damage
            // word: the reference discards it and leaves the existing data alone. Every other size seeds the block
            // from the initialized defaults and overlays min(chunk, 196) bytes.
            if (field.payloadSize != 2)
            {
                std::uint8_t block[WaterData::kWireSize];
                seed_water_block(block);
                const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
                std::memcpy(block, data, copied);
                result.data = read_water_data(block);
                result.data.layer1UvScale = 100.0f;
                result.data.layer2UvScale = 100.0f;
                result.data.layer3UvScale = 100.0f;
                result.data.layer1AmplitudeScale = 1.0f;
                result.data.layer2AmplitudeScale = 0.5f;
                result.data.layer3AmplitudeScale = 0.25f;
            }
            // SetAttackDamage(0) is dropped: the port has no TESAttackDamageForm field yet.
        }
        else if (tag == "DNAM")
        {
            // DNAM is the same block without the trailing resets. GetChunkData copies min(chunk, 196) over the
            // initialized member, so a short chunk keeps the defaults it does not overwrite.
            std::uint8_t block[WaterData::kWireSize];
            seed_water_block(block);
            const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
            std::memcpy(block, data, copied);
            result.data = read_water_data(block);
        }
        else if (tag == "NNAM")
        {
            result.noiseMap = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ANAM")
        {
            if (field.payloadSize < 1)
            {
                result.error = "WATR ANAM is shorter than 1 byte";
                return result;
            }
            result.opacity = data[0];
        }
        else if (tag == "FNAM")
        {
            if (field.payloadSize < 1)
            {
                result.error = "WATR FNAM is shorter than 1 byte";
                return result;
            }
            result.flags = data[0];
        }
        else if (tag == "SNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.sound, "SNAM", result.error))
                return result;
        }
        else if (tag == "XNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.actorEffect, "XNAM", result.error))
                return result;
        }
        else if (tag == "MNAM")
        {
            result.material = read_c_string(data, field.payloadSize);
        }
        else if (tag == "GNAM")
        {
            // GetChunkData(pWaterWeatherControl, 12) reads all three FormIds.
            if (field.payloadSize < 12)
            {
                result.error = "WATR GNAM is shorter than 12 bytes";
                return result;
            }
            for (std::size_t i = 0; i < result.relatedWaters.size(); ++i)
                result.relatedWaters[i] = read_u32(data + i * 4);
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_water_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_water(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESWaterForm(std::move(fields));
}

void register_water_form()
{
    register_form_constructor(78, sizeof(TESWaterForm), &construct_water_record);
}
