#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI

// TESObjectTREE (form type 37).
//
// Reference shape: TESBoundTreeObject, TESModelTree, TESIconTree and BGSDestructibleObjectForm, plus the seed array
// (NiTPrimitiveArray<unsigned int> at +0x5c), TreeRecordData at +0x6c and the NiPoint2 billboard size at +0x8c; the
// reference asserts 0x94. The port keeps what a tree consumer reads - the .spt model path, bound volume, full name,
// icon, seeds, CNAM tree data and BNAM billboard size - and lets the compiler choose the size.
//
// TESObjectTREE::LoadForm is 0x0051bbc0 (the vtable entry; the reference's Load alias is the same code). InitItem is
// 0x0051bb80, Save 0x0051bfb0, GetRandomSeed 0x0051c360 and GetIndexForSeed 0x0051ba90. OBND reuses BoundVolume, whose
// radius is BoundVolume::radius (TESBoundObject::GetBoundSize, 0x0050ebf0).

// TreeRecordData, the 32-byte CNAM block (include/TreeRecordData.h). Endian (0x00414290) swaps all eight words. The
// names are the reference's; 0x00, 0x08 and 0x10 are float settings whose constants (g_011c3ec0_arg1,
// runtimeFloatSettingDefault696 and g_011c3d00_arg1) are not recovered, so the port defaults them to 0. The other
// defaults are the ones the constructor at 0x0051b6e0 writes.
struct TreeRecordData
{
    float firstRecordValue = 0.0f;        // +0x00  m_fFirstRecordValue
    float fiveFloatEndianRecord = 5.0f;   // +0x04  FiveFloatEndianRecord
    float shadowParameters = 0.0f;        // +0x08  ShadowParameters
    float fourthShadowValue = 0.5f;       // +0x0c  m_fFourthShadowValue
    float treeVisualSettings = 0.0f;      // +0x10  TreeVisualSettings
    std::int32_t shadowRadius = 128;      // +0x14  m_iShadowRadius (constructor writes 0x80)
    float rustleMagnitude = 1.0f;         // +0x18  m_fRustleMagnitude
    float rustleSpeed = 1.0f;             // +0x1c  m_fRustleSpeed
};

static_assert(sizeof(TreeRecordData) == 32, "TreeRecordData is the 32-byte CNAM chunk");

// What a TREE record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct TreeFields
{
    std::string editorId;                     // EDID
    std::string model;                        // MODL; TESModelTree stores a SpeedTree .spt path
    BoundVolume bounds;                       // OBND
    std::string fullName;                     // FULL
    std::string icon;                         // ICON; TESIconTree texture path
    std::vector<std::uint32_t> seeds;         // SNAM, every uint32 in file order
    TreeRecordData data;                      // CNAM; defaults survive when the chunk is absent
    // BNAM, NiPoint2 width/height. The constructor's DAT_011f4980 default is not recovered, so the port uses (0, 0).
    std::array<float, 2> billboardSize{0.0f, 0.0f};
    std::string error;
};

// LoadForm's switch: EDID, OBND, MODL/MODT, ICON, DEST/DSTD, SNAM, CNAM and BNAM. MODL is the model path; MODT is the
// texture list and is skipped, as are DEST/DSTD until the destruction component exists. Unknown tags are ignored, as
// the reference switch has no default case. A fixed-size chunk shorter than its reader is an error rather than a
// default. The reference inserts only non-zero SNAM values into SeedArray; the port keeps the raw list in file order.
TreeFields decode_tree(const std::uint8_t* payload, std::size_t size);

class TESObjectTREE : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 37;
    TESObjectTREE() noexcept { set_form_type(kFormType); }
    explicit TESObjectTREE(TreeFields fields);
    ~TESObjectTREE() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& icon() const noexcept { return icon_; }
    const std::vector<std::uint32_t>& seeds() const noexcept { return seeds_; }
    const TreeRecordData& data() const noexcept { return data_; }
    const std::array<float, 2>& billboard_size() const noexcept { return billboardSize_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    std::string icon_;
    std::vector<std::uint32_t> seeds_;
    TreeRecordData data_;
    std::array<float, 2> billboardSize_{0.0f, 0.0f};
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_tree_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 37 with the factory. Safe to call more than once; a duplicate registration is refused.
void register_tree_form();
