#include "tes_menu_icon.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

BGSMenuIcon::BGSMenuIcon(MenuIconFields fields) : icon_(std::move(fields.icon))
{
    set_form_type(kFormType);
}

MenuIconFields decode_menu_icon(const std::uint8_t* payload, std::size_t size)
{
    MenuIconFields result;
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
        if (tag == "ICON")
            result.icon = read_c_string(data, field.payloadSize);
        else if (tag == "OBND" && field.payloadSize < 12)
        {
            // The reference dispatches OBND to TESForm's generic handler; MICN has no bound-data component of its own.
            result.error = "MICN OBND is shorter than 12 bytes";
            return result;
        }
        // EDID remains registry-owned; the reference loader ignores unknown tags.
    }
    return result;
}

FormBase* construct_menu_icon_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_menu_icon(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSMenuIcon(std::move(fields));
}

void register_menu_icon_form()
{
    register_form_constructor(BGSMenuIcon::kFormType, sizeof(BGSMenuIcon), &construct_menu_icon_record);
}
