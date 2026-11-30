#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>

#include "tes_object_misc.hpp"

// TESKey / KEYM (form type 46) inherits TESObjectMISC in the reference. It has no distinct Load override, so it keeps
// the same record fields while retaining its own engine type and factory identity.
// Reference constructor: 0x0050a5a0. TESKey::Load is inherited; no TESKey::Load body exists in the recipe.
class TESKey final : public TESObjectMISC
{
public:
    static constexpr std::uint8_t kFormType = 46;
    TESKey() noexcept { set_form_type(kFormType); }
    explicit TESKey(MiscFields fields) : TESObjectMISC(std::move(fields)) { set_form_type(kFormType); }
};

FormBase* construct_key_record(void* memory, const void* record, std::size_t recordBytes);
void register_key_form();
