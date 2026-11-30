#include "tes_object_term.hpp"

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

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// Load reads these through GetChunkData(&value); a chunk that cannot supply the word is malformed.
bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("TERM ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

TESObjectTERM::TESObjectTERM(TermFields fields)
    : model_(std::move(fields.model)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      script_(fields.script), header_(std::move(fields.header)), loopingSound_(fields.loopingSound),
      passwordNote_(fields.passwordNote), difficulty_(fields.difficulty), flags_(fields.flags),
      serverType_(fields.serverType), menuItems_(std::move(fields.menuItems))
{
    set_form_type(kFormType);
}

TermFields decode_term(const std::uint8_t* payload, std::size_t size)
{
    TermFields result;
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
            // LoadBoundData reads 12 bytes unconditionally; a shorter chunk is a malformed record, not a default.
            if (field.payloadSize < 12)
            {
                result.error = "TERM OBND is shorter than 12 bytes";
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
        else if (tag == "MODL")
        {
            // MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the count-prefixed
            // texture-swap list (TESModel::LoadModelData). Reading any of those as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI")
        {
            if (!read_form_id(data, field.payloadSize, result.script, "SCRI", result.error))
                return result;
        }
        else if (tag == "DESC")
        {
            // The terminal header. BGSTerminal inherits TESDescription; FNVEdit marks DESC required and TERM has no
            // WNAM (WNAM is TESObjectACTI's Water Type). The reference only stores the chunk's file offset and reads
            // the text lazily, but the port keeps the decoded string so the value is observable.
            result.header = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SNAM")
        {
            // SetLoopingSound: BGSTerminal::m_pSoundEffect.
            if (!read_form_id(data, field.payloadSize, result.loopingSound, "SNAM", result.error))
                return result;
        }
        else if (tag == "PNAM")
        {
            // BGSTerminal_SetPassword: BGSTerminal::pPassword, a BGSNote.
            if (!read_form_id(data, field.payloadSize, result.passwordNote, "PNAM", result.error))
                return result;
        }
        else if (tag == "DNAM")
        {
            // TerminalCompareData: difficulty, flags, server type, one unused byte. GetChunkData zero-fills the
            // destination and copies min(chunk, 4), so a short chunk keeps its leading bytes and leaves the rest zero.
            std::uint8_t block[4] = {};
            const std::size_t copied = field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block);
            std::memcpy(block, data, copied);
            result.difficulty = block[0];
            result.flags = block[1];
            result.serverType = block[2];
        }
        else if (tag == "ITXT")
        {
            // Load allocates a TerminalMenuItem here and makes it current; RNAM/ANAM/INAM/TNAM then apply to it.
            TermMenuItem item;
            item.itemText = read_c_string(data, field.payloadSize);
            result.menuItems.push_back(std::move(item));
        }
        else if (tag == "RNAM")
        {
            // Load ignores the chunk when no ITXT has started an item.
            if (!result.menuItems.empty())
                result.menuItems.back().resultText = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ANAM")
        {
            if (!result.menuItems.empty())
            {
                if (field.payloadSize < 1)
                {
                    result.error = "TERM ANAM is shorter than 1 byte";
                    return result;
                }
                result.menuItems.back().flags = data[0];
            }
        }
        else if (tag == "INAM")
        {
            if (!result.menuItems.empty() &&
                !read_form_id(data, field.payloadSize, result.menuItems.back().displayNote, "INAM", result.error))
                return result;
        }
        else if (tag == "TNAM")
        {
            if (!result.menuItems.empty() &&
                !read_form_id(data, field.payloadSize, result.menuItems.back().subMenu, "TNAM", result.error))
                return result;
        }
        // DEST/DSTD are skipped until BGSDestructibleObjectForm is ported; CTDA, SCDA/SCVR and the other embedded
        // script chunks belong to the current menu item. Everything else is ignored because the reference switch has
        // no default case.
    }
    return result;
}

FormBase* construct_term_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_term(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectTERM(std::move(fields));
}

void register_term_form()
{
    register_form_constructor(23, sizeof(TESObjectTERM), &construct_term_record);
}
