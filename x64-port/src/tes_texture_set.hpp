#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "form_type.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, the OBND shape

// TXST, the texture set. The retail PDB names the class BGSTextureSet; the port calls it TESTextureSet.
//
// Reference shape: TESBoundObject + BSTextureSet, then TESTexture pTextures[6] at +0x38, DecalData* at +0x80,
// unsigned short iFlags at +0x84 and BSFileEntry* m_ppTextureFileEntries[6] at +0x88; the reference asserts 0xa0. The
// port keeps the values a plugin record supplies - editor ID, bound volume, the six texture paths, the flag word and the
// decal record - and lets the compiler choose the class size. The six BSFileEntry* are archive lookup results built
// after Load, not record data, so they are not ported.
//
// Entry points: BGSTextureSet::BGSTextureSet 0x005922e0, ResetFormData 0x00592450, ClearData 0x005924d0, LoadForm
// 0x005928a0, Save 0x00592810, Compare 0x005926f0, Copy 0x00592560, GetTexture 0x00592e70, SetFullNameByType 0x00592cc0,
// QueueTextureSet 0x005930e0 and CreateNullTextureSet 0x00593140. OBND is TESBoundObject::LoadBoundData (0x0050e810,
// 12 bytes). Textures are TESTexture::ReadTextureData (0x0048e3d0). DecalData::DecalData is 0x00593240 and
// DecalData::Load 0x00593450.
//
// LoadForm's switch, with the exact tags and reader widths:
//   EDID   C string                       SetEditorID_AtRuntime reads up to 0x200 bytes
//   OBND   12 bytes                       LoadBoundData, two ShortPoint3 corners
//   TX00   C string                       TESTexture::ReadTextureData -> pTextures[0]
//   TX01   C string                       pTextures[1]
//   TX02   C string                       pTextures[2]
//   TX03   C string                       pTextures[3]
//   TX04   C string                       pTextures[4]
//   TX05   C string                       pTextures[5]
//   DNAM   2 bytes                        TESFileChunkData16 -> iFlags (unsigned short)
//   DODT   0x24 bytes                     DecalData::Load, the decal record
//
// The tags are TX00-TX05, not MODL/ICON/ICON2, and the record has no HNAM, MNAM, TNAM or FULL case. Unknown tags are
// ignored because the reference switch has no default case. ResetFormData leaves all six textures empty, the decal
// pointer null and iFlags zero; the port's defaults are the same plus DecalData's constructor values.
//
// TESTexture::ReadTextureData opens the chunk as a C string, strips one leading backslash, and clears the slot for an
// empty chunk. A chunk that ends mid-entry for a fixed-size reader is an error, not a default. Several TX0n chunks for
// the same slot are allowed; as in the reference, the last one written wins.

// The six fixed texture slots of the record.
inline constexpr std::size_t kTextureSetTextureCount = 6;

// DODT. DecalData::Load reads sizeof(DecalData::DataRecordView) = 0x24 bytes in one call. The constructor sets every
// field below except flags and the two padding bytes; the port starts those at zero.
struct TextureSetDecalData
{
    static constexpr std::size_t kSize = 0x24;

    float decalMinWidth = 8.0f;                // +0x00
    float decalMaxWidth = 32.0f;               // +0x04
    float decalMinHeight = 8.0f;               // +0x08
    float decalMaxHeight = 32.0f;              // +0x0c
    float projectionDepth = 32.0f;             // +0x10
    float shininess = 4.0f;                    // +0x14
    float parallaxScale = 1.0f;                // +0x18
    std::uint8_t parallaxPasses = 4;           // +0x1c
    std::uint8_t flags = 0;                    // +0x1d
    std::array<std::uint8_t, 2> padding = {};  // +0x1e
    std::uint32_t color = 0xffffffffu;         // +0x20; ARGB
};

static_assert(sizeof(TextureSetDecalData) == TextureSetDecalData::kSize, "TXST DODT must stay 0x24 bytes");
static_assert(offsetof(TextureSetDecalData, decalMaxWidth) == 0x04, "TXST decal max width offset");
static_assert(offsetof(TextureSetDecalData, projectionDepth) == 0x10, "TXST decal projection depth offset");
static_assert(offsetof(TextureSetDecalData, parallaxPasses) == 0x1c, "TXST decal parallax passes offset");
static_assert(offsetof(TextureSetDecalData, color) == 0x20, "TXST decal color offset");

// What a TXST record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct TextureSetFields
{
    std::string editorId;                                            // EDID
    // The reference TXST record has no FULL subrecord and LoadForm has no case for one. The slot is kept because the
    // data class is specified to carry a display name; a retail record leaves it empty.
    std::string fullName;
    BoundVolume bounds;                                              // OBND; 12 bytes
    std::array<std::string, kTextureSetTextureCount> textures{};      // TX00-TX05, indexed by slot
    std::uint16_t flags = 0;                                         // DNAM; 2 bytes
    TextureSetDecalData decal;                                       // DODT; 0x24 bytes
    bool hasDecal = false;                                           // true once DODT was decoded
    std::string error;
};

// LoadForm's switch: EDID, OBND, TX00-TX05, DNAM and DODT. Unknown tags are ignored, as the reference switch has no
// default case. Missing optional tags keep the ResetFormData/DecalData defaults. OBND, DNAM and DODT are fixed-size
// reads, so a chunk shorter than its reader is an error rather than a default.
TextureSetFields decode_texture_set(const std::uint8_t* payload, std::size_t size);

class TESTextureSet final : public FormBase
{
public:
    // form_type.hpp holds TXST at index 4; derive it from the table rather than repeating the number.
    static constexpr std::uint8_t kFormType = form_type::from_signature(form_type::pack_signature("TXST"));
    static constexpr std::size_t kTextureCount = kTextureSetTextureCount;
    static constexpr std::size_t kDecalSize = TextureSetDecalData::kSize;

    static_assert(kFormType == 4, "TXST must be form type index 4 in form_type.hpp");

    TESTextureSet() noexcept { set_form_type(kFormType); }
    explicit TESTextureSet(TextureSetFields fields);
    ~TESTextureSet() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::array<std::string, kTextureSetTextureCount>& textures() const noexcept { return textures_; }
    // Out-of-range slots return an empty string rather than reading past the array.
    const std::string& texture(std::size_t slot) const noexcept;
    std::uint16_t flags() const noexcept { return flags_; }
    bool has_specular() const noexcept { return (flags_ & 1u) == 0; }
    void set_has_specular(bool enabled) noexcept
    {
        if (enabled)
            flags_ &= static_cast<std::uint16_t>(~1u);
        else
            flags_ |= 1u;
    }
    const TextureSetDecalData& decal() const noexcept { return decal_; }
    bool has_decal() const noexcept { return hasDecal_; }

private:
    std::string editorId_;
    std::string fullName_;
    BoundVolume bounds_;
    std::array<std::string, kTextureSetTextureCount> textures_{};
    std::uint16_t flags_ = 0;
    TextureSetDecalData decal_;
    bool hasDecal_ = false;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_texture_set_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 4 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_texture_set_form();
