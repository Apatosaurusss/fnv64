#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// BGSListForm (FLST, form type 85).
//
// Reference shape: TESForm plus BSSimpleList<TESForm*> m_kFormList and unsigned int m_uiFormCount, size 0x24. The port
// keeps the editor ID and the record's LNAM links as 32-bit FormIDs in file order. m_uiFormCount counts forms added at
// runtime by scripts (AddScriptAddedForm / RemoveAllScriptAddedForms), so it starts at zero and is not record data.
//
// BGSListForm::Load is 0x0058fd40 (src/fallout_shared/bgslistform.cpp), ClearData 0x0058fb00, the constructor
// 0x0058f9d0 and InitItem 0x0058fe50. The constructor sets type 0x55 (85). Load's switch has only EDID, OBND and LNAM:
// there is no FULL or SCRI case on this 0x24-byte form, so neither contributes a field here.

// What an FLST record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct FlstFields
{
    std::string editorId;          // EDID
    std::vector<FormId> forms;     // every LNAM FormID, in record order
    std::string error;
};

// Load's switch: EDID, OBND (TESForm::readOBNDSubRecord; BGSListForm has no bound member) and LNAM. Unknown tags are
// ignored, as the reference switch has no default case. An LNAM that is not a whole number of 4-byte FormIDs is
// malformed rather than a default. OBND is validated because its reader is unconditional, but its data has no owner.
FlstFields decode_flst(const std::uint8_t* payload, std::size_t size);

class BGSListForm final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 85;
    BGSListForm() noexcept { set_form_type(kFormType); }
    explicit BGSListForm(FlstFields fields);
    ~BGSListForm() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::vector<FormId>& forms() const noexcept { return forms_; }

private:
    std::string editorId_;
    std::vector<FormId> forms_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_flst_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 85 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_flst_form();
