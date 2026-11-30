#include "tes_load_screen.hpp"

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

// TESTexture::ReadTextureData strips one leading backslash after reading the chunk (0x0048e3d0), and an empty chunk
// clears the name. Keeping the strip here makes a dumped ICON match the reference's stored path.
std::string read_texture_path(const std::uint8_t* data, std::size_t size)
{
    std::string path = read_c_string(data, size);
    if (!path.empty() && path.front() == '\\')
        path.erase(0, 1);
    return path;
}

// Load reads these through GetChunkData(&field), which cannot fail part-way, so a shorter chunk is a malformed record.
bool require_size(LoadScreenFields& result, const char* tag, std::size_t size, std::size_t minimum)
{
    if (size < minimum)
    {
        result.error = std::string("LSCR ") + tag + " is shorter than " + std::to_string(minimum) + " bytes";
        return false;
    }
    return true;
}
} // namespace

TESLoadScreen::TESLoadScreen(LoadScreenFields fields)
    : editorId_(std::move(fields.editorId)), texture_(std::move(fields.texture)), model_(std::move(fields.model)),
      text_(std::move(fields.text)), bounds_(fields.bounds), locations_(std::move(fields.locations)),
      loadScreenType_(fields.loadScreenType), hasOldData_(fields.hasOldData)
{
    set_form_type(kFormType);
}

void TESLoadScreen::reset() noexcept
{
    editorId_.clear();
    texture_.clear();
    model_.clear();
    text_.clear();
    bounds_ = {};
    locations_.clear();
    loadScreenType_ = 0;
    hasOldData_ = false;
}

void TESLoadScreen::assign(const LoadScreenFields& fields)
{
    editorId_ = fields.editorId;
    texture_ = fields.texture;
    model_ = fields.model;
    text_ = fields.text;
    bounds_ = fields.bounds;
    locations_ = fields.locations;
    loadScreenType_ = fields.loadScreenType;
    hasOldData_ = fields.hasOldData;
}

LoadScreenFields decode_load_screen(const std::uint8_t* payload, std::size_t size)
{
    LoadScreenFields result;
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
            if (!require_size(result, "OBND", field.payloadSize, 12))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "ICON")
        {
            result.texture = read_texture_path(data, field.payloadSize);
        }
        else if (tag == "MODL")
        {
            // Not in the reference switch; the port's model path. MODT/MODD/MOSD/MODS stay unread.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DESC")
        {
            // TESLoadScreen::Load overrides TESDescription and stores the chunk text itself, not a file offset.
            result.text = read_c_string(data, field.payloadSize);
        }
        else if (tag == "LNAM")
        {
            // WorldCellRecord is exactly 12 bytes: three FormId-sized words, read in one GetChunkData call.
            if (!require_size(result, "LNAM", field.payloadSize, 12))
                return result;
            LoadScreenLocation location;
            location.formId = read_u32(data);
            location.worldId = read_u32(data + 4);
            location.cellKey = read_u32(data + 8);
            result.locations.push_back(location);
        }
        else if (tag == "FNAM")
        {
            // Deprecated load-screen data: Load warns with kTESLoadScreenWarning and reads no field, so any width is
            // legal and only the presence is significant.
            result.hasOldData = true;
        }
        else if (tag == "WMI1")
        {
            if (!require_size(result, "WMI1", field.payloadSize, 4))
                return result;
            result.loadScreenType = read_u32(data);
        }
        // RNAM/DNAM and every other tag are ignored: the FNV switch has no case for them and no default case.
    }
    return result;
}

FormBase* construct_load_screen_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_load_screen(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESLoadScreen(std::move(fields));
}

void register_load_screen_form()
{
    register_form_constructor(75, sizeof(TESLoadScreen), &construct_load_screen_record);
}
