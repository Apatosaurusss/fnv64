#include "tes_camera_shot.hpp"

#include <cstring>
#include <new>
#include <string>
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

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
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

bool require_size(CamShotFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("CAMS ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

BGSCameraShot::BGSCameraShot(CamShotFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)),
      imageSpaceModifier_(fields.imageSpaceModifier), action_(fields.action), inputObject_(fields.inputObject),
      attacker_(fields.attacker), flags_(fields.flags), minTime_(fields.minTime),
      targetPercent_(fields.targetPercent), timeMultiplier_(fields.timeMultiplier), maxTime_(fields.maxTime),
      cameraValue1_(fields.cameraValue1), cameraValue2_(fields.cameraValue2)
{
    set_form_type(kFormType);
}

CamShotFields decode_camera_shot(const std::uint8_t* payload, std::size_t size)
{
    CamShotFields result;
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
        else if (tag == "MODL")
        {
            // MODT shares this case in the reference (both go to TESModel::LoadModelData), but it is the 24-byte-entry
            // texture list, not the path. MODD/MOSD are one-byte model flags and MODS is the count-prefixed texture-swap
            // list; reading any of those as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MNAM")
        {
            // Image space modifier (IMAD); Load reads a 32-bit value into the image-space form slot.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint32_t)))
                return result;
            result.imageSpaceModifier = read_u32(data);
        }
        else if (tag == "DATA")
        {
            // Load memsets 0x28 bytes and then reads 0x28 bytes, so a short chunk zero-fills every field it does not
            // cover instead of keeping the ResetFormData defaults.
            std::uint8_t block[BGSCameraShot::kDataSize] = {};
            const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
            std::memcpy(block, data, copied);
            result.action = read_u32(block + 0x00);
            result.inputObject = read_u32(block + 0x04);
            result.attacker = read_u32(block + 0x08);
            result.flags = read_u32(block + 0x0c);
            result.minTime = read_f32(block + 0x10);
            result.targetPercent = read_f32(block + 0x14);
            result.timeMultiplier = read_f32(block + 0x18);
            result.maxTime = read_f32(block + 0x1c);
            result.cameraValue1 = read_f32(block + 0x20);
            result.cameraValue2 = read_f32(block + 0x24);
        }
        // OBND is read by the reference but has no home in this class. Everything else is ignored because the switch has
        // no default case.
    }
    return result;
}

FormBase* construct_camera_shot_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_camera_shot(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSCameraShot(std::move(fields));
}

void register_camera_shot_form()
{
    register_form_constructor(BGSCameraShot::kFormType, sizeof(BGSCameraShot), &construct_camera_shot_record);
}
