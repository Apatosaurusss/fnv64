#include "tes_object_lvln.hpp"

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

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

TESLevCharacter::TESLevCharacter(LvlnFields fields)
    : editorId_(std::move(fields.editorId)), listFlags_(fields.listFlags), chanceNone_(fields.chanceNone),
      entries_(std::move(fields.entries))
{
    set_form_type(kFormType);
}

LvlnFields decode_lvln(const std::uint8_t* payload, std::size_t size)
{
    LvlnFields result;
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
        else if (tag == "LVLO")
        {
            // LoadForm memset's the 12-byte LEVELED_OBJECT_FILE and calls GetChunkData(&entry, 12); a shorter chunk is
            // malformed record data rather than a default.
            if (field.payloadSize < 12)
            {
                result.error = "LVLN LVLO is shorter than 12 bytes";
                return result;
            }
            LvlnEntry entry;
            entry.level = read_u16(data);
            entry.form = read_u32(data + 4);
            entry.count = read_u16(data + 8);
            result.entries.push_back(entry);
        }
        else if (tag == "LVLD")
        {
            // GetChunkData(&cChanceNone, ...) always consumes the option byte.
            if (field.payloadSize < 1)
            {
                result.error = "LVLN LVLD is empty";
                return result;
            }
            result.chanceNone = data[0];
        }
        else if (tag == "LVLF")
        {
            if (field.payloadSize < 1)
            {
                result.error = "LVLN LVLF is empty";
                return result;
            }
            result.listFlags = data[0];
        }
        // COED is the preceding entry's ContainerItemExtra, LVLG is the chance global, OBND is the bound volume and
        // MODL/MODT/MODD/MOSD/MODS are model data. All of them are dropped here, and the reference switch has no default
        // case, so any other unknown tag is skipped as well.
    }
    return result;
}

FormBase* construct_lvln_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_lvln(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESLevCharacter(std::move(fields));
}

void register_lvln_form()
{
    register_form_constructor(45, sizeof(TESLevCharacter), &construct_lvln_record);
}
