#include "form_factory.hpp"

namespace
{
// TESDataHandler::CreateFormOfType is a switch of `new T`; this is the same dispatch, filled as types are ported.
FormConstructor g_constructors[121] = {};
std::size_t g_portSizes[121] = {};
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

FormBase* construct_form(std::uint8_t type, void* memory, const void* record, std::size_t recordBytes,
                         const char** error) noexcept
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
        if (!form && error)
            *error = "form constructor rejected the record";
        return form;
    }
    if (error)
        *error = reference_form_type(type) ? "form type not ported yet"
                                           : "handled by ConstructObject, not the factory";
    return nullptr;
}
