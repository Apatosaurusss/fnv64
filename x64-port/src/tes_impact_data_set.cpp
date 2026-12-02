#include "tes_impact_data_set.hpp"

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
} // namespace

BGSImpactDataSet::BGSImpactDataSet(ImpactSetFields fields)
    : editorId_(std::move(fields.editorId)), mappings_(std::move(fields.mappings))
{
    set_form_type(kFormType);
}

ImpactSetFields decode_impact_set(const std::uint8_t* payload, std::size_t size)
{
    ImpactSetFields result;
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
            // TESForm::readOBNDSubRecord reads 12 bytes unconditionally; BGSImpactDataSet stores none of them in its
            // 0x4c layout, so only the length is checked.
            if (field.payloadSize < 12)
            {
                result.error = "IPDS OBND is shorter than 12 bytes";
                return result;
            }
        }
        else if (tag == "DATA")
        {
            // DATA is twelve 32-bit FormIDs, one per material type (reference copies sizeof(ppImpactData) = 48 bytes
            // into a zeroed array and swaps the dwords). GetChunkData keeps a partial trailing dword, so copy what
            // exists into a zeroed block and read all twelve slots.
            std::uint8_t block[BGSImpactDataSet::kMaterialCount * 4] = {};
            std::memcpy(block, data, field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block));
            result.mappings.assign(BGSImpactDataSet::kMaterialCount, ImpactSetMapping{});
            for (std::size_t slot = 0; slot < BGSImpactDataSet::kMaterialCount; ++slot)
            {
                result.mappings[slot].materialType = static_cast<std::uint8_t>(slot);
                result.mappings[slot].impactData = read_u32(block + slot * 4);
            }
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_impact_set_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_impact_set(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSImpactDataSet(std::move(fields));
}

void register_impact_set_form()
{
    register_form_constructor(BGSImpactDataSet::kFormType, sizeof(BGSImpactDataSet), &construct_impact_set_record);
}
