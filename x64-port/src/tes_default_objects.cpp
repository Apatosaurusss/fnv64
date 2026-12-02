#include "tes_default_objects.hpp"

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

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

BGSDefaultObjectManager::BGSDefaultObjectManager(DefaultObjectFields fields)
    : editorId_(std::move(fields.editorId)), objects_(fields.objects)
{
    set_form_type(kFormType);
}

DefaultObjectFields decode_default_objects(const std::uint8_t* payload, std::size_t size)
{
    DefaultObjectFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    std::size_t slot = 0;
    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Load hands the chunk to GetChunkData, which copies 4-byte FormIDs into the pointer array. A chunk that
            // cannot supply a whole one, or that ends mid-ID, is a malformed record, not a default.
            if (field.payloadSize < sizeof(FormId) || field.payloadSize % sizeof(FormId) != 0)
            {
                result.error = "DOBJ DATA is not a whole number of 4-byte FormIDs";
                return result;
            }
            for (std::size_t offset = 0; offset < field.payloadSize; offset += sizeof(FormId))
            {
                // The reference array has exactly DEFAULT_OBJECT_DO_COUNT slots, so a record that keeps going has no
                // place to put the remaining IDs.
                if (slot < kDefaultObjectCount)
                    result.objects[slot++] = read_u32(data + offset);
            }
        }
        // Unknown tags follow the reference's no-default switch.
    }
    return result;
}

FormBase* construct_default_objects_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_default_objects(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSDefaultObjectManager(std::move(fields));
}

void register_default_objects_form()
{
    // DOBJ has no case in the reference factory table, so it registers through the object path like CELL/REFR.
    register_object_constructor(BGSDefaultObjectManager::kFormType, sizeof(BGSDefaultObjectManager),
                              &construct_default_objects_record);
}
