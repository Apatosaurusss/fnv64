#include "tes_global.hpp"

#include <cstring>
#include <new>
#include <string_view>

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
    const auto bits = read_u16(data);
    return bits <= 0x7fffu ? static_cast<std::int16_t>(bits)
                           : static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
}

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

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

TESGlobal::TESGlobal(const GlobalFields& fields)
    : editorId_(fields.editorId), bounds_(fields.bounds), type_(fields.type), value_(fields.value)
{
    set_form_type(kFormType);
}

GlobalFields decode_global(const std::uint8_t* payload, std::size_t size)
{
    GlobalFields result;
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
            result.editorId = read_c_string(data, field.payloadSize);
        else if (tag == "OBND")
        {
            if (field.payloadSize < 12)
            {
                result.error = "GLOB OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "FNAM")
        {
            if (field.payloadSize < 1)
            {
                result.error = "GLOB FNAM is shorter than 1 byte";
                return result;
            }
            result.type = static_cast<char>(data[0]);
        }
        else if (tag == "FLTV")
        {
            if (field.payloadSize < sizeof(float))
            {
                result.error = "GLOB FLTV is shorter than 4 bytes";
                return result;
            }
            result.value = read_f32(data);
        }
        // Unknown chunks follow the reference's no-default switch.
    }
    return result;
}

FormBase* construct_global_record(void* memory, const void* record, std::size_t recordBytes)
{
    const auto fields = decode_global(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESGlobal(fields);
}

void register_global_form()
{
    register_form_constructor(TESGlobal::kFormType, sizeof(TESGlobal), &construct_global_record);
}
