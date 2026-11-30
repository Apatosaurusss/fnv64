#include "tes_object_book.hpp"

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
    const auto bits = read_u16(data);
    return bits <= 0x7fffu ? static_cast<std::int16_t>(bits)
                           : static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
}

std::int8_t read_s8(std::uint8_t bits) noexcept
{
    return bits <= 0x7fu ? static_cast<std::int8_t>(bits)
                         : static_cast<std::int8_t>(static_cast<std::int16_t>(bits) - 0x100);
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(BookFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("BOOK ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

TESObjectBOOK::TESObjectBOOK(BookFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      model_(std::move(fields.model)), icon_(std::move(fields.icon)), messageIcon_(std::move(fields.messageIcon)),
      script_(fields.script), enchantment_(fields.enchantment), enchantmentAmount_(fields.enchantmentAmount),
      hasDescription_(fields.hasDescription), pickupSound_(fields.pickupSound), putdownSound_(fields.putdownSound),
      bookFlags_(fields.bookFlags), teachesSkill_(fields.teachesSkill)
{
    set_form_type(kFormType);
}

BookFields decode_book(const std::uint8_t* payload, std::size_t size)
{
    BookFields result;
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
            if (!require_size(result, "OBND", field.payloadSize, 12))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "FULL")
            result.fullName = read_c_string(data, field.payloadSize);
        else if (tag == "MODL")
            result.model = read_c_string(data, field.payloadSize);
        else if (tag == "ICON")
            result.icon = read_c_string(data, field.payloadSize);
        else if (tag == "MICO")
            result.messageIcon = read_c_string(data, field.payloadSize);
        else if (tag == "SCRI" || tag == "EITM" || tag == "ENAM" || tag == "YNAM" || tag == "ZNAM")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            const auto id = read_u32(data);
            if (tag == "SCRI")
                result.script = id;
            else if (tag == "EITM" || tag == "ENAM")
                result.enchantment = id;
            else if (tag == "YNAM")
                result.pickupSound = id;
            else
                result.putdownSound = id;
        }
        else if (tag == "EAMT" || tag == "ANAM")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint16_t)))
                return result;
            result.enchantmentAmount = read_u16(data);
        }
        else if (tag == "DATA")
        {
            // BookData is exactly two on-disk bytes; the x86 class's following padding is not serialized.
            if (!require_size(result, "DATA", field.payloadSize, 2))
                return result;
            result.bookFlags = data[0];
            result.teachesSkill = read_s8(data[1]);
        }
        else if (tag == "DESC")
        {
            // TESDescription::ReadDescriptionFromFile stores TESFile::GetOffset(), not text or a pointer in DESC.
            result.hasDescription = true;
        }
        // TESModel::LoadModelData handles model auxiliaries; destruction chunks are owned by another component.
        // This data-only object keeps neither subsystem's x86 component layout.
    }
    return result;
}

FormBase* construct_book_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_book(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectBOOK(std::move(fields));
}

void register_book_form()
{
    register_form_constructor(TESObjectBOOK::kFormType, sizeof(TESObjectBOOK), &construct_book_record);
}
