#include "tes_lev_spell.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
// LVLO is the reference's 12-byte LEVELED_OBJECT_FILE / LeveledFormEntry, not a packed 8-byte pair. Level sits at
// +0x00, the FormID at +0x04 and the count at +0x08; the two words at +0x02 and +0x0a are alignment padding and are
// skipped. LoadForm zeroes the whole object first, so a chunk that cannot fill it leaves zeros rather than failing.
constexpr std::size_t kLvloSize = 12;
constexpr std::size_t kLvloFormOffset = 4;
constexpr std::size_t kLvloCountOffset = 8;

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

TESLevSpell::TESLevSpell(LvspFields fields)
    : editorId_(std::move(fields.editorId)), chanceNone_(fields.chanceNone), flags_(fields.flags),
      entries_(std::move(fields.entries))
{
    set_form_type(kFormType);
}

LvspFields decode_lvsp(const std::uint8_t* payload, std::size_t size)
{
    LvspFields result;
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
            // The reference memsets the 12-byte entry and calls GetChunkData(&entry, 12): an overlong chunk is read as
            // 12 bytes, a short one leaves its tail at zero.
            std::uint8_t chunk[kLvloSize] = {};
            std::memcpy(chunk, data, field.payloadSize < kLvloSize ? field.payloadSize : kLvloSize);
            LvspEntry entry;
            entry.level = read_u16(chunk);
            entry.formId = read_u32(chunk + kLvloFormOffset);
            entry.count = read_u16(chunk + kLvloCountOffset);
            result.entries.push_back(entry);
        }
        else if (tag == "LVLD")
        {
            // cChanceNone, one byte. The reference initializes its local to zero, so an empty chunk keeps the default.
            if (field.payloadSize > 0)
                result.chanceNone = data[0];
        }
        else if (tag == "LVLF")
        {
            // cLLFlags, one byte. TESLeveledList::Save (0x00488400) writes cChanceNone as LVLD and cLLFlags as LVLF,
            // so LVLF is the flags byte even though the tag names invite the opposite reading.
            if (field.payloadSize > 0)
                result.flags = data[0];
        }
        // OBND (12-byte TESBoundObject bound volume), COED (the preceding entry's ContainerItemExtra) and LVLG (a
        // 4-byte chance-global reference) are read by the reference and dropped here: the port stores no bounds, no
        // entry extra and no TESGlobal link yet. Everything else is ignored because the reference switch has no default
        // case.
    }
    return result;
}

FormBase* construct_lvsp_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_lvsp(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESLevSpell(std::move(fields));
}

void register_lvsp_form()
{
    register_form_constructor(76, sizeof(TESLevSpell), &construct_lvsp_record);
}
