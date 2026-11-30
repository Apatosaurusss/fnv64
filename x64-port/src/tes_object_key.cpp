#include "tes_object_key.hpp"

#include <new>

#include "form_factory.hpp"

FormBase* construct_key_record(void* memory, const void* record, std::size_t recordBytes)
{
    // The reference TESKey has no Load override; TESObjectMISC::Load handles KEYM's shared component tags.
    auto fields = decode_misc(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESKey(std::move(fields));
}

void register_key_form()
{
    register_form_constructor(TESKey::kFormType, sizeof(TESKey), &construct_key_record);
}
