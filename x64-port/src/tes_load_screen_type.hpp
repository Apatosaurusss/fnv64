#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESLoadScreenType (record LSCT, form type 110 = 0x6e).
//
// This is the loading-menu settings record that TESLoadScreen::WMI1 points at: TESLoadScreen::GetLoadScreenTypeDataType
// (0x005a7130) reads this class's +0x18, which is the first dword of the DATA block below. It is not a texture or
// model record; the LSCR record owns the load-screen image and the world-cell list.
//
// Reference shape: TESForm plus unsigned char data[0x58]; the class is 0x70 bytes (0x18 + 0x58), as the PDB size check
// and the factory table both record. The port keeps the decoded block, the editor id and the type byte, and lets the
// compiler choose the class size.
//
// Addresses: constructor 0x005a7160, deleting destructor 0x005a72a0, destructor 0x005a72d0, LoadForm 0x005a72f0,
// LoadScreenTypeData::Endian 0x005a7400, SaveForm 0x005a7630, CopyFrom 0x005a7690, Compare 0x005a76f0; vtable
// 0x01036854, RTTI 0x01186110.
//
// TESLoadScreenType::LoadForm's switch has exactly three cases:
//
//   EDID 0x44494445  editor id. Load allocates GetChunkSize() bytes and calls GetChunkData(buffer, 0x200); like the
//                    other record strings in the port, the chunk is decoded whole rather than cut at 0x1ff.
//   OBND 0x444e424f  readOBNDSubRecord. TESLoadScreenType owns no bounds member (0x70 - 0x18 is all data), so the call
//                    resolves to the TESForm default and the 12 bytes go nowhere. The tag is accepted and dropped
//                    here as well.
//   DATA 0x41544144  ReadTypedData(apFile, data, 88) - the fixed 0x58-byte settings block described below.
//
// There is no default case, so anything else is skipped. In particular there is no ICON or MODL case (no texture or
// model path), no ONAM/ZNAM case (the Fallout 4 rotation-min/max and zoom-min/max pair) and no RNAM/SNAM case (the
// Skyrim initial rotation/scale pair). The only rotation value an LSCT record carries is the Orientation float inside
// DATA at +0x14; the two 40-byte runs inside DATA are the font/tile setting blocks, not strings and not texture paths.
//
// ReadTypedData copies min(chunkSize, 88) bytes into the member, which the constructor has already zeroed
// (LoadScreenTypeData::Initialize, called from TESLoadScreenType::TESLoadScreenType), so a short DATA keeps zero in
// every byte it does not supply. Bytes past 0x58 are not part of the record and are ignored. LoadScreenTypeData::Endian
// swaps all 22 dwords, so every field below is a 32-bit value; the port is little-endian and never swaps.
//
// Layout, offsets from the DATA start (xEdit's LSCT names in the comments):
//
//   +0x00 u32 type                    Type: 0 None, 1 XP Progress, 2 Objective, 3 Tip, 4 Stats
//   +0x04 u32 x                       X
//   +0x08 u32 y                       Y
//   +0x0c u32 width                   Width
//   +0x10 u32 height                  Height
//   +0x14 f32 orientation             Orientation (the rotation of the text window)
//   +0x18 u32 font1                   Font 1
//   +0x1c f32 font1Red                Font 1 Color - Red
//   +0x20 f32 font1Green              Font 1 Color - Green
//   +0x24 f32 font1Blue               Font 1 Color - Blue
//   +0x28 u32 font1Alignment          Font 1 Alignment
//   +0x2c u32[5] unknown1             Unknown byte[20]
//   +0x40 u32 font2                   Font 2
//   +0x44 f32 font2Red                Font 2 Color - Red
//   +0x48 f32 font2Green              Font 2 Color - Green
//   +0x4c f32 font2Blue               Font 2 Color - Blue
//   +0x50 u32 unknown2                Unknown byte[4]
//   +0x54 u32 stats                   Stats
//
// The 20- and 4-byte unknown runs are kept as dwords rather than byte arrays because the reference Endian pass swaps
// them word by word; the bytes are unchanged either way on this little-endian port.

// Type values from the DATA field (xEdit's LSCT enum; LoadingMenu::UpdatePlayerTileVisibilities switches on 1-4).
enum class LoadScreenTypeKind : std::uint32_t
{
    None = 0,
    XpProgress = 1,
    Objective = 2,
    Tip = 3,
    Stats = 4,
};

// The 0x58-byte DATA block, member order and types matching the reference bytes.
struct LsctData
{
    static constexpr std::size_t kSize = 0x58;

    std::uint32_t type = 0;                          // +0x00
    std::uint32_t x = 0;                             // +0x04
    std::uint32_t y = 0;                             // +0x08
    std::uint32_t width = 0;                         // +0x0c
    std::uint32_t height = 0;                        // +0x10
    float orientation = 0.0f;                        // +0x14
    std::uint32_t font1 = 0;                         // +0x18
    float font1Red = 0.0f;                           // +0x1c
    float font1Green = 0.0f;                         // +0x20
    float font1Blue = 0.0f;                          // +0x24
    std::uint32_t font1Alignment = 0;                // +0x28
    std::array<std::uint32_t, 5> unknown1 = {};      // +0x2c (unknown byte[20])
    std::uint32_t font2 = 0;                         // +0x40
    float font2Red = 0.0f;                           // +0x44
    float font2Green = 0.0f;                         // +0x48
    float font2Blue = 0.0f;                          // +0x4c
    std::uint32_t unknown2 = 0;                      // +0x50 (unknown byte[4])
    std::uint32_t stats = 0;                         // +0x54
};

static_assert(sizeof(LsctData) == LsctData::kSize, "LSCT DATA must stay 0x58 bytes");
static_assert(offsetof(LsctData, type) == 0x00, "LSCT type offset");
static_assert(offsetof(LsctData, x) == 0x04, "LSCT x offset");
static_assert(offsetof(LsctData, y) == 0x08, "LSCT y offset");
static_assert(offsetof(LsctData, width) == 0x0c, "LSCT width offset");
static_assert(offsetof(LsctData, height) == 0x10, "LSCT height offset");
static_assert(offsetof(LsctData, orientation) == 0x14, "LSCT orientation offset");
static_assert(offsetof(LsctData, font1) == 0x18, "LSCT font 1 offset");
static_assert(offsetof(LsctData, font1Red) == 0x1c, "LSCT font 1 red offset");
static_assert(offsetof(LsctData, font1Alignment) == 0x28, "LSCT font 1 alignment offset");
static_assert(offsetof(LsctData, unknown1) == 0x2c, "LSCT unknown 20-byte run offset");
static_assert(offsetof(LsctData, font2) == 0x40, "LSCT font 2 offset");
static_assert(offsetof(LsctData, unknown2) == 0x50, "LSCT unknown 4-byte run offset");
static_assert(offsetof(LsctData, stats) == 0x54, "LSCT stats offset");

// What an LSCT record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct LoadScreenTypeFields
{
    std::string editorId;   // EDID
    LsctData data;          // DATA; the constructor's zero block until DATA replaces it
    std::string error;
};

// EDID and DATA. OBND is accepted and dropped (TESLoadScreenType has no bounds member). Unknown tags are ignored, as
// the reference switch has no default case. A short DATA is not an error: the missing bytes stay zero, matching
// ReadTypedData's min(copy) into the zeroed member.
LoadScreenTypeFields decode_load_screen_type(const std::uint8_t* payload, std::size_t size);

class TESLoadScreenType final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 110;
    static constexpr std::size_t kDataSize = LsctData::kSize;

    TESLoadScreenType() noexcept { set_form_type(kFormType); }
    explicit TESLoadScreenType(LoadScreenTypeFields fields);
    ~TESLoadScreenType() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const LsctData& data() const noexcept { return data_; }

private:
    std::string editorId_;
    LsctData data_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_load_screen_type_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 110 with the factory. Safe to call more than once; register_form_constructor refuses a duplicate.
void register_load_screen_type_form();
