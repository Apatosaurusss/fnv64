#include "tes_load_screen_type.hpp"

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

// LoadScreenTypeData::Endian swaps every field as a 32-bit word, so the floats are copied through their bits rather
// than aliased.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// Decodes the 0x58-byte block field by field at the offsets documented in the header.
LsctData decode_data(const std::uint8_t* data) noexcept
{
    LsctData result;
    result.type = read_u32(data + 0x00);
    result.x = read_u32(data + 0x04);
    result.y = read_u32(data + 0x08);
    result.width = read_u32(data + 0x0c);
    result.height = read_u32(data + 0x10);
    result.orientation = read_f32(data + 0x14);
    result.font1 = read_u32(data + 0x18);
    result.font1Red = read_f32(data + 0x1c);
    result.font1Green = read_f32(data + 0x20);
    result.font1Blue = read_f32(data + 0x24);
    result.font1Alignment = read_u32(data + 0x28);
    for (std::size_t word = 0; word < result.unknown1.size(); ++word)
        result.unknown1[word] = read_u32(data + 0x2c + word * 4);
    result.font2 = read_u32(data + 0x40);
    result.font2Red = read_f32(data + 0x44);
    result.font2Green = read_f32(data + 0x48);
    result.font2Blue = read_f32(data + 0x4c);
    result.unknown2 = read_u32(data + 0x50);
    result.stats = read_u32(data + 0x54);
    return result;
}
} // namespace

TESLoadScreenType::TESLoadScreenType(LoadScreenTypeFields fields)
    : editorId_(std::move(fields.editorId)), data_(fields.data)
{
    set_form_type(kFormType);
}

LoadScreenTypeFields decode_load_screen_type(const std::uint8_t* payload, std::size_t size)
{
    LoadScreenTypeFields result;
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
        else if (tag == "DATA")
        {
            // ReadTypedData copies min(chunk, 0x58) into the member the constructor zeroed. A short block therefore
            // keeps zero in the bytes it does not supply, and a longer block loses the tail.
            std::array<std::uint8_t, LsctData::kSize> block{};
            const std::size_t copied =
                field.payloadSize < block.size() ? field.payloadSize : block.size();
            std::memcpy(block.data(), data, copied);
            result.data = decode_data(block.data());
        }
        // OBND goes to TESForm::readOBNDSubRecord and has no member here; everything else is ignored, as the
        // reference switch has no default case.
    }
    return result;
}

FormBase* construct_load_screen_type_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_load_screen_type(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESLoadScreenType(std::move(fields));
}

void register_load_screen_type_form()
{
    register_form_constructor(TESLoadScreenType::kFormType, sizeof(TESLoadScreenType),
                              &construct_load_screen_type_record);
}
