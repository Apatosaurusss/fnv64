#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT

// TESObjectTERM (form type 23), the port's BGSTerminal.
//
// Reference shape: TESObjectACTI plus TESDescription and the terminal's own menu list, password and 4-byte
// TerminalCompareData; the reference asserts 0xa8. The port keeps the values the terminal menus and hacking code read -
// model, bound volume, full name, script, header, looping sound, password, the DNAM bytes and the menu items - and lets
// the compiler choose the size.
//
// BGSTerminal::BGSTerminal is 0x004ffaa0, Load 0x00500000, InitItem 0x004ffcb0, ResetFormData 0x004ffc50,
// ClearData 0x004ffc90, SaveForm 0x00500a40, CopyFrom 0x00500cb0, Compare 0x00500e60, AddMenuItem 0x00501170 and
// ClearMenuItemList 0x00501050.
//
// The header is DESC, not WNAM: WNAM is TESObjectACTI's Water Type. BGSTerminal inherits TESDescription, its Load
// handles 'DESC' through TESDescription::ReadDescriptionFromFile (0x00482d50), and loaders treat DESC as the required
// terminal description that the computer menu shows above the items. TERM has no WNAM subrecord at all.
//
// OBND reuses BoundVolume, whose radius is BoundVolume::radius (TESBoundObject::GetBoundSize, 0x0050ebf0).

// One entry of the terminal's menu: ITXT starts a new item, the following RNAM/ANAM/INAM/TNAM fill it in. The embedded
// result script (SCDA/SCVR/...), SLSD/SCVR variables and CTDA conditions are not ported yet, so they are skipped.
struct TermMenuItem
{
    std::string itemText;                // ITXT; the visible line, cpTranslate
    std::string resultText;              // RNAM; the text shown after the item is chosen
    std::uint8_t flags = 0;              // ANAM; 0x01 Add Note, 0x02 Force Redraw
    FormId displayNote = 0;              // INAM; BGSNote shown when the item is chosen
    FormId subMenu = 0;                  // TNAM; another TERM opened by the item
};

// What a TERM record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct TermFields
{
    std::string editorId;                // EDID
    std::string model;                   // MODL
    BoundVolume bounds;                  // OBND
    std::string fullName;                // FULL
    FormId script = 0;                   // SCRI; TESScriptableForm::m_pFormScript
    std::string header;                  // DESC; the terminal header text (TESDescription), not WNAM
    FormId loopingSound = 0;             // SNAM; BGSTerminal::m_pSoundEffect, set by SetLoopingSound
    FormId passwordNote = 0;             // PNAM; BGSTerminal::pPassword (BGSNote)
    std::uint8_t difficulty = 0;         // DNAM byte 0; Base Hacking Difficulty, 0 Very Easy .. 5 Requires Key
    std::uint8_t flags = 0;              // DNAM byte 1; 0x01 Leveled, 0x02 Unlocked, 0x04 Alternate Colors,
                                         // 0x08 Hide Welcome Text when displaying Image
    std::uint8_t serverType = 0;         // DNAM byte 2; terminal server choice, 0 .. 9
    std::vector<TermMenuItem> menuItems; // ITXT/RNAM/ANAM/INAM/TNAM, in record order
    std::string error;
};

// Load's switch (0x00500000): EDID, OBND, FULL, MODL (MODT/MODD/MOSD/MODS are model data, not paths), SCRI,
// DEST/DSTD (dropped until the destruction component exists), DESC, SNAM, PNAM, DNAM and the ITXT menu-item group.
// CTDA belongs to the current menu item and is skipped with the item's script. Unknown tags are ignored, as the
// reference has no default case. A fixed-size chunk shorter than its reader is an error rather than a default.
TermFields decode_term(const std::uint8_t* payload, std::size_t size);

class TESObjectTERM : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 23;
    TESObjectTERM() noexcept { set_form_type(kFormType); }
    explicit TESObjectTERM(TermFields fields);
    ~TESObjectTERM() override = default;

    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId script() const noexcept { return script_; }
    const std::string& header() const noexcept { return header_; }
    FormId looping_sound() const noexcept { return loopingSound_; }
    FormId password_note() const noexcept { return passwordNote_; }
    std::uint8_t difficulty() const noexcept { return difficulty_; }
    std::uint8_t flags() const noexcept { return flags_; }
    // TerminalStateAccess::IsFlagSet (0x00501250) and IsUnlocked (0x005015d0) test the DNAM flag byte.
    bool is_leveled() const noexcept { return (flags_ & 0x01) != 0; }
    bool is_unlocked() const noexcept { return (flags_ & 0x02) != 0; }
    std::uint8_t server_type() const noexcept { return serverType_; }
    const std::vector<TermMenuItem>& menu_items() const noexcept { return menuItems_; }

private:
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    FormId script_ = 0;
    std::string header_;
    FormId loopingSound_ = 0;
    FormId passwordNote_ = 0;
    std::uint8_t difficulty_ = 0;
    std::uint8_t flags_ = 0;
    std::uint8_t serverType_ = 0;
    std::vector<TermMenuItem> menuItems_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_term_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 23 with the factory. Safe to call more than once.
void register_term_form();
