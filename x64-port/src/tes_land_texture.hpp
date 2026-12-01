#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "form_store.hpp"
#include "form_type.hpp"

class FormRegistry;
class TESGrass;
class TESTextureSet;

// TESLandTexture (form type 18, LTEX), the landscape texture record.
//
// Reference shape: TESForm + BGSTextureSet* pTextureSet at +0x18, TextureParameterBlock HavokData at +0x1c (three
// bytes), unsigned char cSpecularExponent at +0x1f and BSSimpleList<TESGrass*> TextureGrassList at +0x20; the
// reference asserts 0x28. The port keeps what a plugin record supplies - editor ID, the texture-set FormID, the three
// HNAM parameter bytes, the specular exponent and the grass FormIDs in file order - and lets the compiler choose the
// class size. The BSSimpleList node chain and the TESGrass*/BGSTextureSet* pointer fixups belong to InitItem, not to
// Load, so they are not ported.
//
// Entry points: TESLandTexture::TESLandTexture 0x00540c50, ResetFormData 0x00540d80, Load 0x005412a0, InitItem
// 0x00540fe0, ClearData 0x00540dc0, CopyFrom 0x00540de0, Compare 0x00540ec0, SaveForm 0x00541440 and Delete
// 0x00540ce0. OBND is TESForm::readOBNDSubRecord (12 bytes); TESLandTexture has no bounds component of its own.
//
// Load's switch, with the exact tags and reader widths:
//   EDID   C string                       SetEditorID_AtRuntime; GetChunkData(editorID, 0x200)
//   OBND   12 bytes                       TESForm::readOBNDSubRecord; no member in the 0x28-byte layout
//   TNAM   4 bytes                        FormID of the BGSTextureSet (the texture files), not a path
//   HNAM   3 bytes                        TextureParameterBlock HavokData: the material/havok type and its parameters
//   SNAM   1 byte                         cSpecularExponent
//   GNAM   4 bytes                        FormID of a TESGrass; appended in file order when non-zero
//
// The reference loads the fixed sizes through TESFile::GetChunkData, which copies min(chunk, width) and leaves the
// rest of the destination alone. TNAM/GNAM are read into zeroed locals, so a short chunk zero-fills the tail there;
// HNAM and SNAM are read straight into the live members that ResetFormData seeded with {2, 30, 30} and 30, so their
// untouched tail bytes keep those defaults. A longer chunk is truncated to the reader width in every case. Broken
// subrecord framing is an error from the shared walk. Unknown tags are skipped, as the reference switch has no default
// case; that includes MNAM, which Load never reads.

// HNAM, the three-byte TextureParameterBlock HavokData. Field names follow the reference's m_ucParameter1..3; the
// first byte selects the material/havok type. ResetFormData seeds 2, 30, 30.
struct LandTextureHavokData
{
    static constexpr std::size_t kSize = 3;

    std::uint8_t parameter1 = 2;    // +0x00; material/havok type
    std::uint8_t parameter2 = 30;   // +0x01
    std::uint8_t parameter3 = 30;   // +0x02
};

static_assert(sizeof(LandTextureHavokData) == LandTextureHavokData::kSize,
              "LTEX HNAM must stay 3 bytes");

// What an LTEX record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct LandTextureFields
{
    static constexpr std::size_t kEditorIdLimit = 0x200;

    std::string editorId;                            // EDID; the reader caps at 0x200 bytes
    FormId textureSet = 0;                           // TNAM; BGSTextureSet reference
    LandTextureHavokData havok;                      // HNAM; ResetFormData defaults survive a short chunk
    std::uint8_t specularExponent = 30;              // SNAM; ResetFormData default
    std::vector<FormId> grass;                       // GNAM; file order, zero entries dropped
    std::string error;
};

struct LandTextureInitResult
{
    std::size_t removedGrass = 0;
    bool missingTextureSet = false;
    bool alreadyInitialized = false;
    std::string error;
};

// Load's switch: EDID, OBND, TNAM, HNAM, SNAM and GNAM. Unknown tags are ignored. A short fixed chunk copies its
// leading bytes and leaves the destination's seeded tail; broken framing sets error.
LandTextureFields decode_land_texture(const std::uint8_t* payload, std::size_t size);

class TESLandTexture final : public FormBase
{
public:
    // form_type.hpp holds LTEX at index 18; derive it from the table rather than repeating the number.
    static constexpr std::uint8_t kFormType = form_type::from_signature(form_type::pack_signature("LTEX"));
    static constexpr std::size_t kHavokSize = LandTextureHavokData::kSize;
    static constexpr std::size_t kEditorIdLimit = LandTextureFields::kEditorIdLimit;

    static_assert(kFormType == 18, "LTEX must be form type index 18 in form_type.hpp");

    TESLandTexture() noexcept { set_form_type(kFormType); }
    explicit TESLandTexture(LandTextureFields fields);
    ~TESLandTexture() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    // TNAM. The referenced BGSTextureSet owns the diffuse/normal paths; the LTEX itself stores a FormID, not text.
    FormId texture_set() const noexcept { return textureSet_; }
    const LandTextureHavokData& havok() const noexcept { return havok_; }
    std::uint8_t specular_exponent() const noexcept { return specularExponent_; }
    const std::vector<FormId>& grass() const noexcept { return grass_; }
    // InitItem fixups use stable IDs and checked registry lookups, never integer-cast pointers.
    LandTextureInitResult init_item(FormRegistry& registry);

private:
    std::string editorId_;
    FormId textureSet_ = 0;
    LandTextureHavokData havok_;
    std::uint8_t specularExponent_ = 30;
    std::vector<FormId> grass_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_land_texture_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 18 with the factory. Safe to call more than once; a duplicate registration is refused.
void register_land_texture_form();
