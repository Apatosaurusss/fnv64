#include "tes_object_cont.hpp"

#include <cstring>
#include <new>
#include <string_view>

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

float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof value);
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
} // namespace

TESObjectCONT::TESObjectCONT(ContFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), weight_(fields.weight), dataFlags_(fields.dataFlags),
      sound_(fields.sound), script_(fields.script), impactDataSet_(fields.impactDataSet),
      voiceType_(fields.voiceType), items_(std::move(fields.items))
{
    set_form_type(kFormType);
}

ContFields decode_cont(const std::uint8_t* payload, std::size_t size)
{
    ContFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // Index of the last CNTO still waiting for its COED. The reference keeps the same thing in DAT_011c9348 and clears
    // it once the COED has been read, so a second COED in a row does nothing.
    std::optional<std::size_t> pendingItem;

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
                result.error = "CONT OBND is shorter than 12 bytes";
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
            // MODT/MODD/MOSD are model flags and texture data and MODS is the texture-swap list, as in STAT; they are
            // not a path even though 0x00516580 routes MODT/MODD/MOSD to TESModel::LoadModelData as well.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // 0x00516580 calls ReadTypedData(apFile, &Data, 1) into TESObjectCONTData at +0x98, and ResetFormData
            // (0x00516330) clears that byte. The one-byte chunk is therefore the flag byte. A full four-byte chunk is
            // the container weight the format defines, which the reference's one-byte path never loads.
            if (field.payloadSize >= 4)
                result.weight = read_f32(data);
            else if (field.payloadSize >= 1)
                result.dataFlags = data[0];
        }
        else if (tag == "SCRI")
        {
            if (field.payloadSize >= 4)
                result.script = read_u32(data);
        }
        else if (tag == "CNTO")
        {
            // CNTOChunkData is FormID + count and GetChunkData reads exactly eight bytes.
            if (field.payloadSize < 8)
            {
                result.error = "CONT CNTO is shorter than 8 bytes";
                return result;
            }
            ContItem item;
            item.formId = read_u32(data);
            item.count = static_cast<std::int32_t>(read_u32(data + 4));
            result.items.push_back(item);
            pendingItem = result.items.size() - 1;
        }
        else if (tag == "COED")
        {
            // ContainerItemExtra: owner FormId, rank/flags word, health float.
            if (!pendingItem)
                continue;
            if (field.payloadSize < 12)
            {
                result.error = "CONT COED is shorter than 12 bytes";
                return result;
            }
            ContItemExtra extra;
            extra.owner = read_u32(data);
            extra.rankFlags = read_u32(data + 4);
            extra.health = read_f32(data + 8);
            result.items[*pendingItem].extra = extra;
            pendingItem.reset();
        }
        else if (tag == "SNAM")
        {
            if (field.payloadSize >= 4)
                result.sound = read_u32(data);
        }
        else if (tag == "QNAM")
        {
            if (field.payloadSize >= 4)
                result.impactDataSet = read_u32(data);
        }
        else if (tag == "RNAM")
        {
            if (field.payloadSize >= 4)
                result.voiceType = read_u32(data);
        }
        // Everything else is ignored, including COCT: the reference switch has no case for it, so the count is not
        // checked and the CNTO list itself is authoritative.
    }
    return result;
}

FormBase* construct_cont_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_cont(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectCONT(std::move(fields));
}

void register_cont_form()
{
    register_form_constructor(27, sizeof(TESObjectCONT), &construct_cont_record);
}
