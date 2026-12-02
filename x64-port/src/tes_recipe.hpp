#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// BGSRecipe (the reference class is TESRecipe; form type 106, signature RCPE).
//
// Reference shape: TESForm + TESFullName, size 0x5c. Recipe data sits at +0x24 (16 bytes), the
// condition set at +0x34, the ingredient/output/garbage lists at +0x3c/+0x44/+0x4c, and the
// category/subcategory pointers at +0x54/+0x58. Addresses: constructor 0x005a7c50, ClearData
// 0x005a80a0, InitItem 0x005a7e00 and Load 0x005a8110.
//
// The FNV Load switch is not COBJ's shape. It reads:
//   EDID  var   editor id, NUL terminated
//   OBND  12    object bounds, owned by the form base
//   FULL  var   full name, owned by TESFullName
//   DATA  16    RecipeCraftingInfo:
//                 +0  required skill (ActorValue index), int32
//                 +4  required skill level, int32
//                 +8  category FormID (TESRecipeCategory, form type 107)
//                 +12 subcategory FormID (TESRecipeCategory)
//   CTDA  28    TESConditionItem, repeated in record order
//   RCIL  4     required ingredient item FormID; starts an ingredient record
//   RCOD  4     output item FormID; starts an output record
//   RCQY  4     quantity for the record started by the most recent RCIL/RCOD
//
// There is no BNAM workbench tag, no CNAM/NAM1 output pair and no RNAM required-item list in an
// FNV RCPE record. The workbench/category links are the two FormIDs in DATA. A RCIL/RCOD without
// a following RCQY, a RCQY without a preceding item, and a zero quantity are not added, matching
// the reference finalisation test (item != 0 and quantity > 0).
//
// Unknown tags are ignored, as the reference switch has no default case. A fixed-size chunk
// shorter than its reader is malformed, not a default: DATA below 16 and RCIL/RCOD/RCQY below 4
// are errors, and CTDA below 28 is an error. Longer fixed-size chunks use their leading bytes,
// as the reference readers copy only their declared size.

// One raw 28-byte TESConditionItem (CTDA) image.
using RecipeCondition = std::array<std::uint8_t, 28>;

// One RCIL/RCOD item paired with the quantity from its RCQY.
struct RecipeItem
{
    FormId formId = 0;              // RCIL or RCOD
    std::uint32_t quantity = 0;     // RCQY
};

// What an RCPE record supplies. Kept separate from the object so a record can be decoded and
// checked without constructing a form.
struct RecipeFields
{
    std::string editorId;                       // EDID
    std::int32_t requiredSkill = -1;            // DATA +0; ClearData's SetSkill(-1)
    std::int32_t requiredSkillLevel = 0;        // DATA +4
    FormId category = 0;                        // DATA +8, TESRecipeCategory FormID
    FormId subCategory = 0;                     // DATA +12, TESRecipeCategory FormID
    std::vector<RecipeItem> ingredients;        // RCIL/RCQY, record order
    std::vector<RecipeItem> outputs;            // RCOD/RCQY, record order
    std::vector<RecipeCondition> conditions;    // CTDA, 28 bytes each, record order
    std::string error;
};

// Decodes the fields above. See the tag table in the comment block for the exact sizes.
RecipeFields decode_recipe(const std::uint8_t* payload, std::size_t size);

class BGSRecipe : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 106;

    BGSRecipe() noexcept { set_form_type(kFormType); }
    explicit BGSRecipe(RecipeFields fields);
    ~BGSRecipe() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    std::int32_t required_skill() const noexcept { return requiredSkill_; }
    std::int32_t required_skill_level() const noexcept { return requiredSkillLevel_; }
    FormId category() const noexcept { return category_; }
    FormId sub_category() const noexcept { return subCategory_; }
    const std::vector<RecipeItem>& ingredients() const noexcept { return ingredients_; }
    const std::vector<RecipeItem>& outputs() const noexcept { return outputs_; }
    const std::vector<RecipeCondition>& conditions() const noexcept { return conditions_; }

private:
    std::string editorId_;
    std::int32_t requiredSkill_ = -1;
    std::int32_t requiredSkillLevel_ = 0;
    FormId category_ = 0;
    FormId subCategory_ = 0;
    std::vector<RecipeItem> ingredients_;
    std::vector<RecipeItem> outputs_;
    std::vector<RecipeCondition> conditions_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_recipe_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 106 with the factory. A second registration is refused by register_form_constructor.
void register_recipe_form();
