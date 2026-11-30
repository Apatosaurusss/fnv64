#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// BGSConstructibleObject (form type 50, record COBJ).
//
// Reference shape: TESObjectMISC (TESBoundObject, TESFullName, TESModelTextureSwap, TESIcon,
// TESScriptableForm, TESValueForm, TESWeightForm, BGSDestructibleObjectForm, BGSMessageIcon and
// BGSPickupPutdownSounds) plus two members at +0xac/+0xb0; the factory table records 0xb4 as the
// class size. The port keeps the values a recipe consumer reads and lets the compiler choose the
// size.
//
// Addresses: constructor 0x004f93b0, InitializeData 0x004f9570, InitItem (LoadFormReferences)
// 0x004f95a0, Load 0x004f96f0, Save 0x004f9a90, Copy 0x004f9b80, Compare 0x004f9c10,
// GetItemList 0x004f9bf0 and the destructor 0x004f94b0. Destroy is 0x004f9480.
//
// The reference Load switch is deliberately small. It reads EDID, OBND, FULL, MODL/MODT/MODD/
// MOSD/MODS, ICON, MICO, SCRI, DEST/DSTD, DATA, RNAM and CNAM. The two class members are:
//   RNAM 4  required item list, a BGSListForm FormID (pRequiredItems at +0xac)
//   CNAM 4  created item, a TESBoundObject FormID (pCreatedItem at +0xb0)
// There is no count, workbench, condition or component-pair member in the reference class, and
// the reference Save writes only those two words (0x4d414e52 / 0x4d414e43).
//
// The recipe-facing fields this data class exposes are therefore split between the tags the
// reference really reads and the tags the FNV/FO4 recipe formats use for the same concepts:
//   EDID string   editor id
//   CNAM 4        created item FormID
//   NAM1 4        created item count (uint32; default 1, the usual "one output" recipe count)
//   BNAM 4        required workbench / recipe category FormID (KYWD)
//   RNAM 4        required item list FormID (BGSListForm; reference tag)
//   CTDA 28       raw TESConditionItem blobs, repeated, record order
//   CNTO 8        component pair: FormID + int32 count, repeated, record order
//   FVPA 4        component FormID, followed by
//   FVPL 4        component count; the pair is folded into one ConstructibleComponent
// CNTO and FVPA/FVPL are alternative encodings of the requested component list; the reference
// COBJ itself carries RNAM instead of either. Both pair forms are accepted so a caller can decode
// either convention without losing order.
// Unknown tags are ignored, as the reference switch has no default case. A fixed-size chunk
// shorter than its reader is malformed, not a default: CNAM/NAM1/BNAM/RNAM/FVPA/FVPL below 4,
// CNTO below 8 and CTDA below 28 are errors. A longer CTDA is truncated to the 28-byte item, and
// a FVPL without a preceding FVPA is ignored.

// One raw 28-byte TESConditionItem (CTDA) image.
using ConditionBlob = std::array<std::uint8_t, 28>;

// One required component: CNTO's FormID/count pair, or an FVPA/FVPL pair.
struct ConstructibleComponent
{
    FormId formId = 0;      // CNTO +0 / FVPA
    std::int32_t count = 0; // CNTO +4 / FVPL
};

// What a COBJ record supplies. Kept separate from the object so a record can be decoded and
// checked without constructing a form, which is also how a bulk scan counts failures.
struct ConstructibleFields
{
    std::string editorId;                  // EDID
    FormId createdItem = 0;                // CNAM, 4 bytes
    std::int32_t createdCount = 1;         // NAM1, 4 bytes; one output when the chunk is absent
    FormId workbench = 0;                  // BNAM, 4 bytes; KYWD workbench/category
    FormId requiredItemList = 0;           // RNAM, 4 bytes; BGSListForm (reference member)
    std::vector<ConditionBlob> conditions; // CTDA, 28 bytes each, record order
    std::vector<ConstructibleComponent> components; // CNTO or FVPA/FVPL, record order
    std::string error;
};

// Decodes the fields above. See the tag table in the comment block for the exact sizes.
ConstructibleFields decode_constructible(const std::uint8_t* payload, std::size_t size);

class BGSConstructibleObject : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 50;

    BGSConstructibleObject() noexcept { set_form_type(kFormType); }
    explicit BGSConstructibleObject(ConstructibleFields fields);
    ~BGSConstructibleObject() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    FormId created_item() const noexcept { return createdItem_; }
    std::int32_t created_count() const noexcept { return createdCount_; }
    FormId workbench() const noexcept { return workbench_; }
    // The reference stores the workbench/category keyword in the same slot the recipe menu calls
    // the category; the alias keeps both vocabularies available.
    FormId recipe_category() const noexcept { return workbench_; }
    FormId required_item_list() const noexcept { return requiredItemList_; }
    const std::vector<ConditionBlob>& conditions() const noexcept { return conditions_; }
    const std::vector<ConstructibleComponent>& components() const noexcept { return components_; }

private:
    std::string editorId_;
    FormId createdItem_ = 0;
    std::int32_t createdCount_ = 1;
    FormId workbench_ = 0;
    FormId requiredItemList_ = 0;
    std::vector<ConditionBlob> conditions_;
    std::vector<ConstructibleComponent> components_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_constructible_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 50 with the factory. A second registration is refused by register_form_constructor.
void register_constructible_form();
