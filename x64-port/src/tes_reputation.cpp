#include "tes_reputation.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
// GetChunkData copies only the bytes the chunk holds; the rest of the destination stays zero. Reading through this
// helper keeps a short DATA chunk at its low bytes with the missing high bytes zero, which is what the reference's
// zero-initialised storage yields.
std::uint32_t read_u32(const std::uint8_t* data, std::size_t available) noexcept
{
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4 && index < available; ++index)
        value |= static_cast<std::uint32_t>(data[index]) << (index * 8);
    return value;
}

// The reference reaches the float through a four-byte typed read (and byte-swaps it on a big-endian file), so the bit
// pattern is copied rather than aliased.
float read_f32(const std::uint8_t* data, std::size_t available) noexcept
{
    const auto bits = read_u32(data, available);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// TESTexture::ReadTextureData removes exactly one leading backslash before storing the path; both ICON and MICO take
// that route (MICO through BGSMessageIcon::LoadMessageIconChunk). An empty chunk clears the path.
std::string read_texture_path(const std::uint8_t* data, std::size_t size)
{
    std::string path = read_c_string(data, size);
    if (!path.empty() && path.front() == '\\')
        path.erase(0, 1);
    return path;
}
} // namespace

TESReputation::TESReputation(ReputationFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), icon_(std::move(fields.icon)),
      messageIcon_(std::move(fields.messageIcon)), maximumReputation_(fields.maximumReputation)
{
    set_form_type(kFormType);
}

ReputationFields decode_reputation(const std::uint8_t* payload, std::size_t size)
{
    ReputationFields result;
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
        const auto available = static_cast<std::size_t>(field.payloadSize);

        if (tag == "EDID")
        {
            // Load does GetChunkData(pEditorId, 0x200) after alloca(GetChunkSize()). A chunk longer than 0x200 is
            // truncated to 0x1ff bytes plus a forced NUL; an exact 0x200-byte chunk is copied whole.
            const auto capped =
                available > kReputationEditorIdBytes ? kReputationEditorIdBytes - 1 : available;
            result.editorId = read_c_string(data, capped);
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, available);
        }
        else if (tag == "ICON")
        {
            result.icon = read_texture_path(data, available);
        }
        else if (tag == "MICO")
        {
            result.messageIcon = read_texture_path(data, available);
        }
        else if (tag == "DATA")
        {
            // ReputationLimitData::m_fMaximumReputation. The reference reads sizeof(data) == 4 bytes; a longer chunk
            // contributes its leading bytes, a shorter one zero-fills the rest.
            result.maximumReputation = read_f32(data, available);
        }
        // OBND is handled by TESForm::readOBNDSubRecord. TESReputation has no bound-data member, so those 12 bytes are
        // consumed and dropped rather than stored. Everything else is ignored, as the switch has no default case.
    }
    return result;
}

FormBase* construct_reputation_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_reputation(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESReputation(std::move(fields));
}

void register_reputation_form()
{
    register_form_constructor(TESReputation::kFormType, sizeof(TESReputation), &construct_reputation_record);
}
