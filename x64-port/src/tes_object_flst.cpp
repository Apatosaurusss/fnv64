#include "tes_object_flst.hpp"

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

BGSListForm::BGSListForm(FlstFields fields)
    : editorId_(std::move(fields.editorId)), forms_(std::move(fields.forms))
{
    set_form_type(kFormType);
}

FlstFields decode_flst(const std::uint8_t* payload, std::size_t size)
{
    FlstFields result;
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
        else if (tag == "LNAM")
        {
            // Each LNAM holds 4-byte FormIDs. A chunk that cannot supply a whole one, or that ends mid-ID, is a
            // malformed record, not a default. Reading every complete word keeps a multi-ID chunk in file order.
            if (field.payloadSize == 0 || field.payloadSize % sizeof(FormId) != 0)
            {
                result.error = "FLST LNAM is not a whole number of 4-byte FormIDs";
                return result;
            }
            for (std::size_t offset = 0; offset < field.payloadSize; offset += sizeof(FormId))
                result.forms.push_back(read_u32(data + offset));
        }
        else if (tag == "OBND" && field.payloadSize < 12)
        {
            // TESForm::readOBNDSubRecord reads 12 bytes unconditionally; BGSListForm stores none of them in its 0x24
            // layout, so only the length is checked.
            result.error = "FLST OBND is shorter than 12 bytes";
            return result;
        }
        // FULL/SCRI have no case in BGSListForm::Load; everything else is ignored because the reference switch has no
        // default case.
    }
    return result;
}

FormBase* construct_flst_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_flst(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSListForm(std::move(fields));
}

void register_flst_form()
{
    register_form_constructor(85, sizeof(BGSListForm), &construct_flst_record);
}
