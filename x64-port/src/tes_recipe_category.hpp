#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// BGSRecipeCategory (RCCT, form type 107). The reference class is TESRecipeCategory, size 0x28:
// TESForm + TESFullName + one ByteFlags byte at +0x24 with three padding bytes. The port keeps
// the editor id, the full name and that flag byte, and lets the compiler choose the object size.
//
// Entry points: constructor 0x005a77b0, Load 0x005a7910, destructor 0x005a78a0, Save 0x005a7a90,
// Copy 0x005a7b00, Compare 0x005a7b60 and scalar deleting destructor 0x005a7870. ReadTypedData is
// the shared TESForm::LoadData at 0x004861f0. The factory's ConstructObject case 107 (`new
// BGSRecipeCategory`) and the AddFormToDataHandler case 107 (head of the recipe-category list)
// are in src/fallout_shared/tesdatahandler.cpp.
//
// Load first checks GetTESForm() == 0x6B, then LoadRecordHeader and SetInitializationState(false).
// Its switch has no default case, so an unknown tag is skipped. The tags it handles:
//   EDID 0x44494445  editor id; Load allocas GetChunkSize() and calls GetChunkData(buffer, 0x200),
//                    then SetEditorID_AtRuntime. Stored as a NUL-terminated string.
//   OBND 0x444E424F  generic TESForm::readOBNDSubRecord, 12 bytes (two int16[3] corners). RCCT has
//                    no bounds component, so the port only validates the width.
//   FULL 0x4C4C5546  TESFullNameLoader::LoadFullNameChunk: the full name, a NUL-terminated string.
//                    This is a name, not a texture path; RCCT has no ICON/MICN case.
//   DATA 0x41544144  one ByteFlags byte, read through ReadTypedData(&data, sizeof(data) == 1).
//                    ReadTypedData copies min(chunk size, 1), so a short or empty chunk leaves the
//                    remaining bytes zero rather than failing.
//
// There is no ICON, DESC, MODL or other path tag in an FNV RCCT record, and no other data field.
// A longer fixed-size chunk uses its leading byte (ReadTypedData truncates at the field width).

struct RecipeCategoryFields
{
    std::string editorId;              // EDID
    std::string fullName;              // FULL, the TESFullName string
    std::uint8_t data = 0;             // DATA, ByteFlags; zero when the chunk is absent or empty
    std::string error;
};

// Decodes EDID, OBND, FULL and DATA. Unknown tags are ignored.
RecipeCategoryFields decode_recipe_category(const std::uint8_t* payload, std::size_t size);

class BGSRecipeCategory final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 107;

    BGSRecipeCategory() noexcept { set_form_type(kFormType); }
    explicit BGSRecipeCategory(RecipeCategoryFields fields);
    ~BGSRecipeCategory() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::uint8_t data() const noexcept { return data_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::uint8_t data_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_recipe_category_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 107 with the factory. A second registration is refused by register_form_constructor.
void register_recipe_category_form();
