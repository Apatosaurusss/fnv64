#include "form_factory.hpp"

#include <cstring>
#include <string_view>

#include "plugin_header.hpp"

namespace
{
// TESDataHandler::CreateFormOfType is a switch of `new T`; this is the same dispatch, filled as types are ported.
FormConstructor g_constructors[121] = {};
std::size_t g_portSizes[121] = {};

// The engine hands an EDID chunk to a C-string consumer, so the terminator is optional and a missing one means "the
// whole chunk". An embedded NUL ends the string.
void read_c_string(const std::uint8_t* data, std::size_t size, std::string& out)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    out.assign(text, nul ? static_cast<std::size_t>(nul - text) : size);
}
} // namespace

const ReferenceFormType* reference_form_type(std::uint8_t type) noexcept
{
    // 104 entries, linear like FindFormEnumIndex (0x00486890); the cache the engine kept is not needed at this size.
    for (const auto& entry : kReferenceFormTypes)
        if (entry.type == type)
            return &entry;
    return nullptr;
}

bool register_form_constructor(std::uint8_t type, FormConstructor construct) noexcept
{
    return register_form_constructor(type, 0, construct);
}

bool register_form_constructor(std::uint8_t type, std::size_t portSize, FormConstructor construct) noexcept
{
    if (!construct || type >= 121 || !reference_form_type(type))
        return false;
    if (g_constructors[type])
        return false;
    g_constructors[type] = construct;
    g_portSizes[type] = portSize;
    return true;
}

bool register_object_constructor(std::uint8_t type, std::size_t portSize, FormConstructor construct) noexcept
{
    // ConstructObject allocates cells, worldspaces, references and landscapes itself, so they have no case in the
    // 104-case switch; they still need the same dispatch here.
    if (!construct || type == 0 || type >= 121)
        return false;
    if (g_constructors[type])
        return false;
    g_constructors[type] = construct;
    g_portSizes[type] = portSize;
    return true;
}

std::size_t port_form_size(std::uint8_t type) noexcept
{
    return type < 121 ? g_portSizes[type] : 0;
}

FormConstructor form_constructor(std::uint8_t type) noexcept
{
    return type < 121 ? g_constructors[type] : nullptr;
}

bool decode_editor_id(const void* record, std::size_t recordBytes, std::string* out) noexcept
{
    if (!out)
        return false;
    out->clear();
    const auto* bytes = static_cast<const std::uint8_t*>(record);
    const auto index = index_plugin_subrecords(bytes, recordBytes);
    if (!index.error.empty())
        return false;
    for (const auto& field : index.fields)
    {
        if (std::string_view(field.type.data(), field.type.size()) != "EDID")
            continue;
        // The first EDID wins; the engine's Load only reads the chunk it finds first.
        read_c_string(bytes + field.payloadOffset, field.payloadSize, *out);
        return true;
    }
    return false;
}

FormBase* construct_form(std::uint8_t type, void* memory, const void* record, std::size_t recordBytes,
                         const char** error, std::string* editorId) noexcept
{
    if (error)
        *error = nullptr;
    if (type >= 121)
    {
        if (error)
            *error = "form type out of range";
        return nullptr;
    }
    if (FormConstructor construct = g_constructors[type])
    {
        FormBase* form = construct(memory, record, recordBytes);
        if (form)
        {
            if (editorId)
                (void)decode_editor_id(record, recordBytes, editorId);
        }
        else if (error)
            *error = "form constructor rejected the record";
        return form;
    }
    if (error)
        *error = reference_form_type(type) ? "form type not ported yet"
                                           : "handled by ConstructObject, not the factory";
    return nullptr;
}
