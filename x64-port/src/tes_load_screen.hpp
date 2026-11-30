#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND, shared with every TESBoundObject

// TESLoadScreen (form type 75, record LSCR).
//
// Reference shape: TESForm, TESTexture, TESDescription; the factory table records 0x40 as the class size. The port
// keeps the values the loading menu reads and lets the compiler choose the size.
//
// Entry points: TESLoadScreen::Load 0x005a68d0, constructor 0x005a66e0, ClearData 0x005a6880, InitItem 0x005a6b70,
// ClearLoadFormList 0x005a6e50, InitializeComponent (Save) 0x005a68b0 and IsDefaultLoadScreen 0x005a7110.
//
// Load's switch has no default case, so an unknown tag is skipped. The tags it does handle:
//   EDID 0x44494445  editor id; Load copies the chunk with GetChunkData(buffer, 0x200), so 0x200 is the width it
//                    tells the file reader, and SetEditorID_AtRuntime keeps the string.
//   OBND 0x444e424f  TESBoundObject::LoadBoundData (0x0050e810), exactly 12 bytes: two int16[3] corners.
//   ICON 0x4e4f4349  TESTexture::ReadTextureData (0x0048e3d0): the load-screen image path, the only path tag an LSCR
//                    record actually carries. A single leading '\' is stripped and an empty chunk clears it.
//   DESC 0x43534544  loading-screen text. This class does not use TESDescription::ReadDescriptionFromFile
//                    (0x00482d50, which stores only the file offset); Load reads the chunk and calls cDescText.Set.
//   LNAM 0x4d414e4c  one WorldCellRecord, exactly 12 bytes (auiFormId, uiWorldID, uiCellKey), appended to
//                    LoadFormList. Repeated tags accumulate in file order.
//   FNAM 0x4d414e46  deprecated load-screen data. Load only emits kTESLoadScreenWarning and reads no field.
//   WMI1 0x31494d57  the TESLoadScreenType FormId, 4 bytes. Load ignores a zero value, leaving the null default.
//
// MODL is not read by the reference. It is accepted here as the port's model path (MODL only, exactly like STAT/ACTI;
// MODT/MODD/MOSD/MODS are model data, not paths) so an LSCR record written that way still yields a path.
//
// Rotation/zoom: the FNV reference has none. TESLoadScreen::Load has no ONAM/ZNAM case (the FO4 shape: rotation min/max
// int16 pair, 4 bytes; zoom min/max float pair, 8 bytes) and no RNAM/SNAM case (the Skyrim shape: initial rotation
// int16[3], 6 bytes; initial scale float, 4 bytes). The only ...NAM case in the switch is FNAM, the deprecated-data
// warning above, so those tags are skipped as unknown rather than given invented widths. Rotation/zoom, when it exists,
// comes from the TESLoadScreenType that WMI1 points at (GetLoadScreenTypeDataType, 0x005a7130, reads that type's
// +0x18), not from the LSCR record.

// WorldCellRecord (src/tesloadscreen.h asserts 12 bytes with all three fields at 0, 4 and 8). Stored as the serialized
// ids; InitItem remaps them later.
struct LoadScreenLocation
{
    FormId formId = 0;            // auiFormId, an interior cell
    FormId worldId = 0;           // uiWorldID, an exterior worldspace
    std::uint32_t cellKey = 0;    // uiCellKey, TESWorldSpace::BuildCellKey
};

// What an LSCR record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct LoadScreenFields
{
    std::string editorId;                 // EDID
    std::string texture;                  // ICON; leading '\' stripped like TESTexture::ReadTextureData
    std::string model;                    // MODL only; not present in reference LSCR records
    std::string text;                     // DESC; the chunk itself, not a file offset
    BoundVolume bounds;                   // OBND, 12 bytes
    std::vector<LoadScreenLocation> locations;   // LNAM, 12 bytes per entry
    FormId loadScreenType = 0;            // WMI1; 0 means none, matching the null TESLoadScreenType*
    bool hasOldData = false;              // FNAM was present; Load warns and keeps nothing
    std::string error;
};

// Decodes EDID, OBND, ICON, MODL, DESC, LNAM, FNAM and WMI1. Unknown tags are ignored. A fixed-size chunk shorter
// than its reader (OBND/LNAM 12, WMI1 4) is a malformed record, not a default; FNAM can be any width because the
// reference only warns for it.
LoadScreenFields decode_load_screen(const std::uint8_t* payload, std::size_t size);

class TESLoadScreen : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 75;
    TESLoadScreen() noexcept { set_form_type(kFormType); }
    explicit TESLoadScreen(LoadScreenFields fields);
    ~TESLoadScreen() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& texture() const noexcept { return texture_; }
    const std::string& model() const noexcept { return model_; }
    const std::string& text() const noexcept { return text_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::vector<LoadScreenLocation>& locations() const noexcept { return locations_; }
    FormId load_screen_type() const noexcept { return loadScreenType_; }
    bool has_old_data() const noexcept { return hasOldData_; }

    // The override pair: ClearData/ClearLoadFormList resets, CopyLoadScreenData copies the list plus the type.
    void reset() noexcept;
    void assign(const LoadScreenFields& fields);

private:
    std::string editorId_;
    std::string texture_;
    std::string model_;
    std::string text_;
    BoundVolume bounds_;
    std::vector<LoadScreenLocation> locations_;
    FormId loadScreenType_ = 0;
    bool hasOldData_ = false;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_load_screen_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 75 with the factory. Safe to call more than once. register_builtin_forms lives in
// tes_object_stat.cpp, so a caller that wants LSCR in the aggregate table must call this too.
void register_load_screen_form();
