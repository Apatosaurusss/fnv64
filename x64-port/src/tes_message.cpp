#include "tes_message.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_menu_icon.hpp"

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
bool read_u32_chunk(const std::uint8_t* data, std::size_t size, std::uint32_t& out, const char* tag,
                    std::string& error)
{
    if (size < 4)
    {
        error = std::string("MESG ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}

// The embedded result script is not decoded yet. Its chunks are kept payload-only, in file order, so a later script
// loader can consume the same bytes the record carried.
bool is_script_chunk(std::string_view tag) noexcept
{
    return tag == "ISCR" || tag == "SCHR" || tag == "SCDA" || tag == "SCTX" || tag == "SLSD" || tag == "SCVR" ||
           tag == "SCRO";
}
} // namespace

BGSMessage::BGSMessage(MessageFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      description_(std::move(fields.description)), icon_(fields.icon), flags_(fields.flags),
      displayTime_(fields.displayTime), menuItems_(std::move(fields.menuItems))
{
    set_form_type(kFormType);
}

MessageIconResolution BGSMessage::resolve_icon_reference(const FormRegistry& registry)
{
    if (icon_ == 0)
        return {};
    if (registry.find_as<BGSMenuIcon>(icon_))
        return {};
    icon_ = 0;
    return {true};
}

MessageFields decode_message(const std::uint8_t* payload, std::size_t size)
{
    MessageFields result;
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
                result.error = "MESG OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "DESC")
        {
            // TESDescription stores the file offset; the port keeps the decoded chunk so the value is observable.
            result.description = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "INAM")
        {
            // The record-wide icon is a BGSMenuIcon FormID. MESG uses INAM here, not the ICON/MICO texture tags.
            if (!read_u32_chunk(data, field.payloadSize, result.icon, "INAM", result.error))
                return result;
        }
        else if (tag == "DNAM")
        {
            if (!read_u32_chunk(data, field.payloadSize, result.flags, "DNAM", result.error))
                return result;
        }
        else if (tag == "TNAM")
        {
            if (!read_u32_chunk(data, field.payloadSize, result.displayTime, "TNAM", result.error))
                return result;
        }
        else if (tag == "ITXT")
        {
            // ITXT is the button header: a new item starts here. A chunk with no text byte cannot even hold the
            // optional terminator, so it is malformed rather than an empty caption.
            if (field.payloadSize < 1)
            {
                result.error = "MESG ITXT is shorter than 1 byte";
                return result;
            }
            MessageMenuItem item;
            item.text = read_c_string(data, field.payloadSize);
            result.menuItems.push_back(std::move(item));
        }
        else if (is_script_chunk(tag))
        {
            // The script belongs to the current ITXT; the reference ignores it when no button has started.
            if (!result.menuItems.empty())
            {
                auto& script = result.menuItems.back().script;
                script.insert(script.end(), data, data + field.payloadSize);
            }
        }
        // CTAD is the current button's condition set and is skipped until TESCondition is ported. Everything else is
        // ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_message_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_message(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSMessage(std::move(fields));
}

void register_message_form()
{
    register_form_constructor(98, sizeof(BGSMessage), &construct_message_record);
}
