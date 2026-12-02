#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// ActorValueInfo (AVIF, form type 89), the first actor-value record ported as data.
//
// Reference shape: TESForm + TESFullName + TESDescription + TESIcon, 0xc4 bytes total, with the actor-value tail
// inside that object. The record loader is ActorValueInfo::Load (0x006701a0); the factory constructor is
// ActorValueInfo::ActorValueInfo
// (0x0066fe40), and TESDataHandler::CreateFormOfType calls it as ActorValueInfo(-1, 0).
//
//   EDID 0x44494445  editor id; read with GetChunkData(buffer, 512)
//   OBND 0x444e424f  TESBoundObject::LoadBoundData (0x0050e810), exactly 12 bytes; AVIF has no bound-data member
//   FULL 0x4c4c5546  TESFullName::LoadFullNameChunk, the display name
//   DESC 0x43534544  TESDescription::ReadDescriptionFromFile (0x00482d50) stores only the plugin-file offset; the
//                    port keeps the chunk bytes/presence because it has no owning TESFile cursor
//   ICON 0x4e4f4349  TESTexture::ReadTextureData (0x0048e3d0); one leading '\' is stripped, an empty chunk clears it
//   ANAM 0x4d414e41  abbreviation; an empty chunk stores ""
//
// Unrecognised tags are skipped because the reference switch has no default case.
//
// Note on the "AV data block": FNV's AVIF has no DATA subrecord. A sweep of the 64 retail FalloutNV.esm AVIF records
// finds only EDID/FULL/DESC/ICON/ANAM (DESC normally holds a single NUL). The values a generic AVIF data block might
// carry - default value and min/max - do not exist here and are not invented. What does exist is the in-memory
// ActorValueInfo tail set by ActorValue::RegisterActorValue, modelled below as ActorValueData:
//
//   +0x44 uFlags (u32)                    runtime skill/attribute/clamp flags
//   +0x48 eAVType (u32)                   ActorValue::Section
//   +0x4c m_pDerivedValueFunction (ptr)   formula callback
//   +0x50 pMappingFunction (ptr)          mapping callback
//   +0x54 pModifiedCallback (ptr)         change callback
//   +0x58 iNumDependentActorValues (i32)
//   +0x5c DependentActorValues[15] (i32)  default ACTOR_VALUE_COUNT (77)
//   +0x98 iEnumCount (i32)
//   +0x9c sEnumNames[10] (ptr)            default null
//
// The callback pointers become presence flags: an x86 address is not meaningful in a 64-bit port.

enum class ActorValueSection : std::uint8_t
{
    Attribute = 0,
    DerivedAttribute = 1,
    Skill = 2,
    AiAttribute = 3,
    Condition = 4,
    IntValue = 5,
    Resistance = 6,
    Variable = 7,
    SectionCount = 8,
};

inline constexpr std::int32_t kActorValueCount = 77;

// The runtime tail of ActorValueInfo. It is not serialized in an AVIF record; the constructor defaults below match
// ActorValueInfo::ActorValueInfo (0x0066fe40).
struct ActorValueData
{
    std::uint32_t flags = 0;                                  // uFlags
    ActorValueSection section = ActorValueSection::Attribute; // eAVType
    bool hasDerivedValueFunction = false;                     // m_pDerivedValueFunction != null
    bool hasMappingFunction = false;                          // pMappingFunction != null
    bool hasModifiedCallback = false;                         // pModifiedCallback != null
    std::int32_t dependentCount = 0;                          // iNumDependentActorValues
    std::array<std::int32_t, 15> dependentValues{};           // DependentActorValues
    std::int32_t enumCount = 0;                               // iEnumCount
    std::array<std::string, 10> enumNames{};                  // sEnumNames, null -> empty

    ActorValueData() { dependentValues.fill(kActorValueCount); }
};

// What an AVIF record supplies plus the actor-value tail. Kept separate from the object so the record can be decoded
// and checked without constructing a form, which is also how the bulk path counts failures.
struct ActorValueFields
{
    std::string editorId;                  // EDID
    std::string fullName;                  // FULL
    std::string description;               // DESC chunk bytes; may be empty when the chunk is a single NUL
    bool hasDescription = false;           // DESC was present
    std::string icon;                      // ICON, leading '\' stripped
    std::string abbreviation;              // ANAM
    ActorValueData data;                   // runtime tail, never decoded from the record
    std::string error;
};

// Decodes EDID, OBND, FULL, DESC, ICON and ANAM. Unknown tags are ignored. OBND is the only fixed-size chunk and a
// width below 12 bytes is a malformed record, not a default.
ActorValueFields decode_actor_value(const std::uint8_t* payload, std::size_t size);

class ActorValueInfo final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 89;
    ActorValueInfo() noexcept { set_form_type(kFormType); }
    explicit ActorValueInfo(ActorValueFields fields);
    ~ActorValueInfo() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& description() const noexcept { return description_; }
    bool has_description() const noexcept { return hasDescription_; }
    const std::string& icon() const noexcept { return icon_; }
    const std::string& abbreviation() const noexcept { return abbreviation_; }

    const ActorValueData& data() const noexcept { return data_; }
    ActorValueData& data() noexcept { return data_; }
    std::uint32_t flags() const noexcept { return data_.flags; }
    bool is_flag_set(std::uint32_t mask) const noexcept { return (data_.flags & mask) != 0; }
    bool is_skill() const noexcept { return data_.section == ActorValueSection::Skill; }
    bool is_attribute() const noexcept { return data_.section == ActorValueSection::Attribute; }

    // The override pair: ClearData then InitializeComponent, followed by Copy's field assignment.
    void reset() noexcept;
    void assign(const ActorValueFields& fields);

private:
    std::string editorId_;
    std::string fullName_;
    std::string description_;
    bool hasDescription_ = false;
    std::string icon_;
    std::string abbreviation_;
    ActorValueData data_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_actor_value_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 89 with the factory. register_builtin_forms lives in tes_object_stat.cpp, so the aggregate table
// needs a separate call to this function.
void register_actor_value_form();
