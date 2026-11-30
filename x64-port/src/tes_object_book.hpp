#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

// TESObjectBOOK (form type 25). The original class is 0xc4 bytes in the x86 build, with BookData at +0xc0.
// This x64 type stores decoded meaning, not the original multiple-inheritance offsets or vtable layout.
// TESObjectBOOK::Load (0x00514930) is in the retail /Od unit src/fallout_shared/tesobjectbook.cpp.
struct BookFields
{
    std::string editorId;                 // EDID
    BoundVolume bounds;                   // OBND: 12-byte ShortPoint3 pair
    std::string fullName;                 // FULL
    std::string model;                    // MODL only; MODT/MODD/MOSD/MODS are model data
    std::string icon;                     // ICON
    std::string messageIcon;              // MICO
    FormId script = 0;                    // SCRI, fixed-width serialized FormID
    FormId enchantment = 0;               // EITM/ENAM, fixed-width serialized FormID
    std::uint16_t enchantmentAmount = 0;   // EAMT/ANAM
    bool hasDescription = false;          // DESC marker exists; the source plugin offset is not in this payload
    FormId pickupSound = 0;               // YNAM
    FormId putdownSound = 0;              // ZNAM
    std::uint8_t bookFlags = 0;            // DATA byte 0; bit 0 means scroll
    std::int8_t teachesSkill = -1;         // DATA byte 1; 0xff means no taught skill
    std::string error;
};

BookFields decode_book(const std::uint8_t* payload, std::size_t size);

class TESObjectBOOK : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 25;
    TESObjectBOOK() noexcept { set_form_type(kFormType); }
    explicit TESObjectBOOK(BookFields fields);
    ~TESObjectBOOK() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& model() const noexcept { return model_; }
    const std::string& icon() const noexcept { return icon_; }
    const std::string& message_icon() const noexcept { return messageIcon_; }
    FormId script() const noexcept { return script_; }
    FormId enchantment() const noexcept { return enchantment_; }
    std::uint16_t enchantment_amount() const noexcept { return enchantmentAmount_; }
    bool has_description() const noexcept { return hasDescription_; }
    FormId pickup_sound() const noexcept { return pickupSound_; }
    FormId putdown_sound() const noexcept { return putdownSound_; }
    std::uint8_t book_flags() const noexcept { return bookFlags_; }
    std::int8_t teaches_skill_index() const noexcept { return teachesSkill_; }
    bool is_scroll() const noexcept { return (bookFlags_ & 1u) != 0; }

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string fullName_;
    std::string model_;
    std::string icon_;
    std::string messageIcon_;
    FormId script_ = 0;
    FormId enchantment_ = 0;
    std::uint16_t enchantmentAmount_ = 0;
    bool hasDescription_ = false;
    FormId pickupSound_ = 0;
    FormId putdownSound_ = 0;
    std::uint8_t bookFlags_ = 0;
    std::int8_t teachesSkill_ = -1;
};

FormBase* construct_book_record(void* memory, const void* record, std::size_t recordBytes);
void register_book_form();
