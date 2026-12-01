#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND, shared with STAT

class FormRegistry;

// BGSMessage (form type 98, record MESG).
//
// Reference shape: TESForm, TESFullName, TESDescription, pIcon, ButtonList, iFlags and iDisplayTime; the factory table
// records 0x40 as the class size. The port keeps the values the message/tutorial menus read and lets the compiler choose
// the size.
//
// Entry points: constructor 0x00590530, ResetFormData 0x005906a0, ClearData 0x005906d0, InitItem 0x005906f0,
// Load 0x00590880, Save 0x00590bc0, ClearButtonList 0x005910d0, GetIsMessageBox 0x00590d00, IsFlagSet 0x00590ed0,
// SetEnabled 0x00590e80 and SetAutoDisplay 0x00590ef0.
//
// Load's switch handles:
//   EDID string   editor id; GetChunkData(buffer, 0x200)
//   OBND 12       TESBoundObject::LoadBoundData (0x0050e810), two int16[3] corners
//   DESC string   TESDescription::ReadDescriptionFromFile (0x00482d50); the port keeps the chunk text
//   FULL string   TESFullNameLoader::LoadFullNameChunk
//   INAM 4        rec. icon, a BGSMenuIcon FormID. MESG's icon tag is INAM, not ICON/MICO: ICON/MICO are texture-path
//                 tags on other forms, while this field stores a form pointer (BGSMessage::SetIcon)
//   DNAM 4        iFlags: 0x01 Message Box, 0x02 Auto Display. ResetFormData sets 1, so the default is 1
//   TNAM 4        iDisplayTime. ResetFormData sets 2, so the default is 2
//   ITXT string   starts a menu button and holds its text
//   CTAD         belongs to the current button; skipped until the condition set is ported
//
// The engine's optional per-button embedded result script is kept raw. ISCR and the embedded-script group
// (SCHR/SCDA/SCTX/SLSD/SCVR/SCRO) that follow an ITXT are appended, payload only, in file order to
// MessageMenuItem::script. FNV has no ITNM tag and no per-button icon; INAM is the single record-wide icon.
//
// Unknown tags are ignored, as the reference switch has no default case. A fixed-size chunk shorter than its reader
// (OBND 12, INAM/DNAM/TNAM 4) is a malformed record, not a default, and an ITXT chunk with no text byte is rejected.

// One menu button of a MESG record. ITXT starts it; the optional result-script chunks before the next ITXT belong to it.
struct MessageMenuItem
{
    std::string text;                    // ITXT; the translated button caption
    std::vector<std::uint8_t> script;    // raw embedded result-script payloads, concatenated in file order; empty if none
};

// What a MESG record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct MessageFields
{
    std::string editorId;                         // EDID
    BoundVolume bounds;                           // OBND, 12 bytes
    std::string fullName;                         // FULL
    std::string description;                      // DESC; the chunk text, not a file offset
    FormId icon = 0;                              // INAM; BGSMenuIcon, 0 means none
    std::uint32_t flags = 1;                      // DNAM; ResetFormData default 1
    std::uint32_t displayTime = 2;                // TNAM; ResetFormData default 2
    std::vector<MessageMenuItem> menuItems;       // ITXT groups, in record order
    std::string error;
};

struct MessageIconResolution
{
    bool missing = false;
};

// Decodes EDID, OBND, DESC, FULL, INAM, DNAM, TNAM, ITXT and the per-button embedded-script chunks. CTAD and every
// other tag are skipped.
MessageFields decode_message(const std::uint8_t* payload, std::size_t size);

class BGSMessage : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 98;
    BGSMessage() noexcept { set_form_type(kFormType); }
    explicit BGSMessage(MessageFields fields);
    ~BGSMessage() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& description() const noexcept { return description_; }
    FormId icon() const noexcept { return icon_; }
    std::uint32_t flags() const noexcept { return flags_; }
    // GetIsMessageBox (0x00590d00) and IsFlagSet (0x00590ed0) test the two flag bits.
    bool is_message_box() const noexcept { return (flags_ & 0x01) != 0; }
    bool is_auto_display() const noexcept { return (flags_ & 0x02) != 0; }
    std::uint32_t display_time() const noexcept { return displayTime_; }
    const std::vector<MessageMenuItem>& menu_items() const noexcept { return menuItems_; }
    // Port of the INAM icon reference part of InitItem; button-condition fixups remain unported.
    MessageIconResolution resolve_icon_reference(const FormRegistry& registry);

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::string fullName_;
    std::string description_;
    FormId icon_ = 0;
    std::uint32_t flags_ = 1;
    std::uint32_t displayTime_ = 2;
    std::vector<MessageMenuItem> menuItems_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_message_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 98 with the factory. Safe to call more than once. register_builtin_forms lives in
// tes_object_stat.cpp, so a caller that wants MESG in the aggregate table must call this too.
void register_message_form();
