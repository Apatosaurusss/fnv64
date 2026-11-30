#include "tes_camera_path.hpp"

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

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// Load reaches every fixed-size chunk through GetChunkData, which copies the available bytes into a zeroed block. A
// short chunk therefore keeps its leading bytes and zero-fills the rest; a longer chunk contributes its leading bytes.
template <std::size_t N>
std::array<std::uint8_t, N> read_zero_filled(const std::uint8_t* data, std::size_t size) noexcept
{
    std::array<std::uint8_t, N> block{};
    std::memcpy(block.data(), data, size < N ? size : N);
    return block;
}

// GetChunkData(editorID, 512): an oversized chunk writes a terminator at byte 511 and copies 511 bytes, so the editor ID
// is capped there. A chunk of 512 bytes or less is copied whole; the port then stops at the first NUL or the chunk end.
std::string read_editor_id(const std::uint8_t* data, std::size_t size)
{
    const auto copied = size > BGSCameraPath::kEditorIdBytes ? BGSCameraPath::kEditorIdBytes - 1 : size;
    return read_c_string(data, copied);
}
} // namespace

BGSCameraPath::BGSCameraPath(CameraPathFields fields)
    : editorId_(std::move(fields.editorId)), flags_(fields.flags), cameraShots_(std::move(fields.cameraShots)),
      parentPath_(fields.parentPath), previousPath_(fields.previousPath), conditions_(std::move(fields.conditions))
{
    set_form_type(kFormType);
}

CameraPathFields decode_camera_path(const std::uint8_t* payload, std::size_t size)
{
    CameraPathFields result;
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
        const std::size_t chunk = field.payloadSize;

        if (tag == "EDID")
        {
            // The reference allocates GetChunkSize() bytes but passes 512 as the reader's maximum.
            result.editorId = read_editor_id(data, chunk);
        }
        else if (tag == "DATA")
        {
            // ReadTypedData(&data, 1). The 1-byte block zero-fills, which matches ResetFormData's cleared flags.
            result.flags = read_zero_filled<BGSCameraPath::kDataBytes>(data, chunk)[0];
        }
        else if (tag == "CTDA")
        {
            // TESConditionItem::Load copies 0x1c bytes into a freshly constructed (zeroed) item. The raw image is kept in
            // record order, including the +0x18 run-on reference link.
            result.conditions.push_back(
                read_zero_filled<BGSCameraPath::kConditionBytes>(data, chunk));
        }
        else if (tag == "SNAM")
        {
            // AddTail((ScriptVariableInfo*)formID). Repeated chunks build the shot list in record order.
            const auto block = read_zero_filled<BGSCameraPath::kShotIdBytes>(data, chunk);
            result.cameraShots.push_back(read_u32(block.data()));
        }
        else if (tag == "ANAM")
        {
            // Load memsets the two-dword pair, reads eight bytes, then assigns pParentPath and pPrevPath. The chunk does
            // not append: a later ANAM replaces both links.
            const auto block = read_zero_filled<BGSCameraPath::kParentLinkBytes>(data, chunk);
            result.parentPath = read_u32(block.data());
            result.previousPath = read_u32(block.data() + 4);
        }
        // OBND is read by the reference but has no home in this class; every other tag is ignored because the switch has
        // no default case.
    }
    return result;
}

FormBase* construct_camera_path_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_camera_path(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSCameraPath(std::move(fields));
}

void register_camera_path_form()
{
    register_form_constructor(BGSCameraPath::kFormType, sizeof(BGSCameraPath), &construct_camera_path_record);
}
