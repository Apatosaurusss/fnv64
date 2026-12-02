#include "tes_object_lvli.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
// LVLO is the reference's 12-byte LEVELED_OBJECT_FILE / LeveledObject, not a packed 8-byte pair. Level sits at
// +0x00, the FormID at +0x04 and the count at +0x08; the two words at +0x02 and +0x0a are alignment padding and are
// skipped.
constexpr std::size_t kLvloSize = 12;
constexpr std::size_t kLvloFormOffset = 4;
constexpr std::size_t kLvloCountOffset = 8;

// LVLD and LVLF each carry one byte.
constexpr std::size_t kByteTagSize = 1;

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

TESLevItem::TESLevItem(LvliFields fields)
    : editorId_(std::move(fields.editorId)), chanceNone_(fields.chanceNone), flags_(fields.flags),
      entries_(std::move(fields.entries))
{
    set_form_type(kFormType);
}

LvliFields decode_lvli(const std::uint8_t* payload, std::size_t size)
{
    LvliFields result;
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
            // readOBNDSubRecord reads 12 bytes unconditionally; TESLevItem keeps none of them, so only the length is
            // checked, as in the FLST port.
            if (field.payloadSize < 12)
            {
                result.error = "LVLI OBND is shorter than 12 bytes";
                return result;
            }
        }
        else if (tag == "LVLD")
        {
            // cChanceNone, one byte. A fixed-size chunk that cannot supply it is malformed, not a default.
            if (field.payloadSize < kByteTagSize)
            {
                result.error = "LVLI LVLD is shorter than 1 byte";
                return result;
            }
            result.chanceNone = data[0];
        }
        else if (tag == "LVLF")
        {
            // cLLFlags, one byte. TESLeveledList::Save (0x00488400) writes cChanceNone as LVLD and cLLFlags as LVLF,
            // so LVLF is the flags byte even though the tag names invite the opposite reading.
            if (field.payloadSize < kByteTagSize)
            {
                result.error = "LVLI LVLF is shorter than 1 byte";
                return result;
            }
            result.flags = data[0];
        }
        else if (tag == "LVLO")
        {
            // GetChunkData copies into a 12-byte LeveledObject; a chunk that cannot fill it is a malformed record.
            // The extra bytes of an oversized chunk are ignored, as the reference's 12-byte read does.
            if (field.payloadSize < kLvloSize)
            {
                result.error = "LVLI LVLO is shorter than 12 bytes";
                return result;
            }
            LvliEntry entry;
            entry.level = read_u16(data);
            entry.formId = read_u32(data + kLvloFormOffset);
            entry.count = read_u16(data + kLvloCountOffset);
            result.entries.push_back(entry);
        }
        // LVLG (chance-none global) and COED (entry extra data) are dropped: the port stores neither a TESGlobal link
        // nor a ContainerItemExtra owner yet. Everything else is ignored because the reference switch has no default
        // case.
    }
    return result;
}

FormBase* construct_lvli_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_lvli(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESLevItem(std::move(fields));
}

void register_lvli_form()
{
    register_form_constructor(52, sizeof(TESLevItem), &construct_lvli_record);
}
