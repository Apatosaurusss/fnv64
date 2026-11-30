#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"

// TESObjectCONT (form type 27), the first inventory-bearing type in the port.
//
// Reference shape: TESBoundAnimObject (TESForm, TESModel, TESBoundObject), TESContainer, TESFullName,
// TESModelTextureSwap, TESScriptableForm, TESWeightForm, TESMagicCasterForm/TESMagicTargetForm,
// BGSDestructibleObjectForm, BGSOpenCloseForm, then three TESSound* and TESObjectCONTData; the reference asserts
// 0x9c. The port keeps the values another subsystem can read and lets the compiler choose the size.
//
// The loader is TESObjectCONT::LoadForm (0x00516580). The constructor (0x005160f0) and ResetFormData (0x00516330)
// fix the defaults: all three sound slots null and the data byte zero.

// CNTO is 8 bytes: a FormId and an int32 count (CNTOChunkData in the reference). Counts are signed because a
// leveled entry can carry a negative count.
struct ContItemExtra
{
    FormId owner = 0;              // m_pForm, the owner FormId the reference stores as a TESForm*
    std::uint32_t rankFlags = 0;   // m_cRank / m_uiRankFlags, one union word in ContainerItemExtra
    float health = 1.0f;           // m_fHealth; ContainerItemExtra's constructor starts at 1.0
};

struct ContItem
{
    FormId formId = 0;
    std::int32_t count = 0;
    // COED belongs to the item that preceded it and never to one that follows.
    std::optional<ContItemExtra> extra;
};

// What a CONT record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how a bulk scan counts failures.
struct ContFields
{
    std::string editorId;                  // EDID
    std::string model;                     // MODL
    BoundVolume bounds;                    // OBND, 12 bytes like TESBoundObject::LoadBoundData (0x0050e810)
    std::string fullName;                  // FULL
    float weight = 0.0f;                   // DATA when the chunk is a full float; see decode_cont
    std::uint8_t dataFlags = 0;            // DATA, the TESObjectCONTData byte at +0x98 (one-byte form)
    FormId sound = 0;                      // SNAM, the area/open sound (TESSound*, SetAreaSound)
    FormId script = 0;                     // SCRI (TESScriptableForm::Initialize, 0x00516580)
    FormId impactDataSet = 0;              // QNAM (SetImpactDataSet_004fb0b0, reached from 0x00516580)
    FormId voiceType = 0;                  // RNAM (BGSTalkingActivator::SetVoiceType, reached from 0x00516580)
    std::vector<ContItem> items;           // CNTO in file order, with any COED extras attached
    std::string error;
};

// TESObjectCONT::LoadForm (0x00516580) accepts EDID, OBND, FULL, MODL/MODD/MOSD/MODT, MODS, SCRI, CNTO/COED,
// DATA, DSTD/DEST, SNAM, QNAM and RNAM, and has no default case, so an unknown tag is skipped. The port handles
// EDID, OBND, FULL, MODL, DATA, SCRI, CNTO, COED, SNAM, QNAM and RNAM:
//   - CNTO shorter than 8 bytes and COED shorter than 12 are structural errors, since the reference reads those
//     widths unconditionally.
//   - COED with no preceding CNTO is ignored, mirroring the null DAT_011c9348 guard.
//   - Missing optional tags keep their defaults, and an empty DATA chunk sets nothing.
ContFields decode_cont(const std::uint8_t* payload, std::size_t size);

class TESObjectCONT : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 27;
    TESObjectCONT() noexcept { set_form_type(kFormType); }
    explicit TESObjectCONT(ContFields fields);
    ~TESObjectCONT() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    float weight() const noexcept { return weight_; }
    std::uint8_t data_flags() const noexcept { return dataFlags_; }
    FormId sound() const noexcept { return sound_; }
    FormId script() const noexcept { return script_; }
    FormId impact_data_set() const noexcept { return impactDataSet_; }
    FormId voice_type() const noexcept { return voiceType_; }
    const std::vector<ContItem>& items() const noexcept { return items_; }

private:
    std::string editorId_;
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    float weight_ = 0.0f;
    std::uint8_t dataFlags_ = 0;
    FormId sound_ = 0;
    FormId script_ = 0;
    FormId impactDataSet_ = 0;
    FormId voiceType_ = 0;
    std::vector<ContItem> items_;
};

// The factory entry: decodes the record and constructs the object in place. Registers type 27.
FormBase* construct_cont_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 27 with the factory. Idempotent in the sense that a second registration is refused by the factory.
void register_cont_form();
