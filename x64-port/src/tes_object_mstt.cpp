#include "tes_object_mstt.hpp"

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

// Load feeds every fixed-width tag to GetChunkData(&value); a chunk that cannot supply the value is malformed.
bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("MSTT ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

BGSMovableStatic::BGSMovableStatic(MsttFields fields)
    : model_(std::move(fields.model)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      script_(fields.script), loopingSound_(fields.loopingSound), data_(fields.data)
{
    set_form_type(kFormType);
}

MsttFields decode_mstt(const std::uint8_t* payload, std::size_t size)
{
    MsttFields result;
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
                result.error = "MSTT OBND is shorter than 12 bytes";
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
            // texture-swap list (FUN_004892d0 / UnpackTextureSwapChunkData, 0x004fbc70). Reading any of those as a
            // string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI")
        {
            // Accepted for ACTI parity; the reference's MSTT switch has no SCRI case, so retail data leaves it zero.
            if (!read_form_id(data, field.payloadSize, result.script, "SCRI", result.error))
                return result;
        }
        else if (tag == "SNAM")
        {
            // MobileObject_SetTalkingActivatorRef (0x004fbf00) stores the chunk word in pSoundLoop (+0x6c).
            if (!read_form_id(data, field.payloadSize, result.loopingSound, "SNAM", result.error))
                return result;
        }
        else if (tag == "DATA")
        {
            // TESForm_LoadData(apFile, &this->data, 1) at 0x004fbc70 copies one byte into +0x70.
            if (field.payloadSize < 1)
            {
                result.error = "MSTT DATA is shorter than 1 byte";
                return result;
            }
            result.data = data[0];
        }
        // DEST/DSTD go to BGSDestructibleObjectForm::LoadDestructibleData and are skipped until that component exists;
        // MODS is the texture-swap list, not a path. Everything else is ignored because the reference switch has no
        // default case.
    }
    return result;
}

FormBase* construct_mstt_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_mstt(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSMovableStatic(std::move(fields));
}

void register_mstt_form()
{
    register_form_constructor(BGSMovableStatic::kFormType, sizeof(BGSMovableStatic), &construct_mstt_record);
}
