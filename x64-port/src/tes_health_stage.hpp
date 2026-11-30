#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

#include "form_base.hpp"
#include "tes_object_stat.hpp" // BoundVolume / OBND

// The four fixed-size health stage forms. They are separate record types but share one 0x20-byte reference shape:
// TESForm (0x18 bytes on x86) followed by one 8-byte DATA block. The port keeps the record-owned values and lets the
// compiler choose the class size.
//
//   type 90  RADS  BGSRadiationStage         constructor 0x00591b70  Load 0x00591ec0
//   type 118 DEHY  BGSDehydrationStage       constructor 0x004010b0  Load 0x00401510
//   type 119 HUNG  BGSHungerStage            constructor 0x00401a10  Load 0x00401cd0
//   type 120 SLPD  BGSSleepDeprivationStage  constructor 0x004020f0  Load 0x00402390
//
// Each Load switch is the same three cases:
//   EDID 0x44494445  editor id; Load asks GetChunkData for 0x200 bytes, so the terminator is optional
//   OBND 0x444e424f  TESForm::readOBNDSubRecord, 12 bytes (two int16[3] corners)
//   DATA 0x41544144  exactly 8 bytes: a 32-bit stage value/index/threshold, then a serialized spell FormID.
//                    TESForm_LoadData copies min(chunk, 8), so a short chunk leaves the remaining bytes zero and a long
//                    chunk is truncated. The reference's endian swaps cover the same two 32-bit words.
//
// A fresh stage has both DATA words zero. The second word is a FormID in the record and is resolved to SpellItem* by
// InitItem; the port keeps the serialized FormID rather than a native pointer.

struct HealthStageData
{
    static constexpr std::size_t kWireSize = 8;
    std::array<std::uint8_t, kWireSize> wire{};

    // +0: m_uiStageLevel / m_uiStageIndex / SpellEntryRecord / m_uiSpellValue depending on the type.
    std::uint32_t stage_value() const noexcept;
    // +4: the spell FormID that InitItem resolves through TESForm::GetFormByID.
    FormId spell_form_id() const noexcept;
};

static_assert(sizeof(HealthStageData) == HealthStageData::kWireSize,
              "the stage DATA block is two 32-bit words");

struct HealthStageFields
{
    std::string editorId;    // EDID
    BoundVolume bounds;      // OBND
    HealthStageData data;    // DATA, exact 8-byte payload; defaults are all zero
    std::string error;
};

// Decodes EDID, OBND and DATA for any of the four stage records. Unknown tags are ignored, as the reference switch has
// no default case. recordType is the four-character signature used in diagnostics (for example "RADS").
HealthStageFields decode_health_stage(const std::uint8_t* payload, std::size_t size, const char* recordType);

// The common object. The reference classes differ only in form type and one member type name; the port models the
// shared record behaviour once and keeps four concrete classes for the factory entries.
class HealthStageForm : public FormBase
{
public:
    explicit HealthStageForm(std::uint8_t formType, HealthStageFields fields);
    ~HealthStageForm() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const HealthStageData& data() const noexcept { return data_; }
    std::uint32_t stage_value() const noexcept { return data_.stage_value(); }
    FormId spell_form_id() const noexcept { return data_.spell_form_id(); }

private:
    std::string editorId_;
    BoundVolume bounds_;
    HealthStageData data_;
};

class BGSRadiationStage final : public HealthStageForm
{
public:
    static constexpr std::uint8_t kFormType = 90;
    static constexpr const char* kSignature = "RADS";

    BGSRadiationStage() : HealthStageForm(kFormType, HealthStageFields{}) {}
    explicit BGSRadiationStage(HealthStageFields fields) : HealthStageForm(kFormType, std::move(fields)) {}
};

class BGSDehydrationStage final : public HealthStageForm
{
public:
    static constexpr std::uint8_t kFormType = 118;
    static constexpr const char* kSignature = "DEHY";

    BGSDehydrationStage() : HealthStageForm(kFormType, HealthStageFields{}) {}
    explicit BGSDehydrationStage(HealthStageFields fields) : HealthStageForm(kFormType, std::move(fields)) {}
};

class BGSHungerStage final : public HealthStageForm
{
public:
    static constexpr std::uint8_t kFormType = 119;
    static constexpr const char* kSignature = "HUNG";

    BGSHungerStage() : HealthStageForm(kFormType, HealthStageFields{}) {}
    explicit BGSHungerStage(HealthStageFields fields) : HealthStageForm(kFormType, std::move(fields)) {}
};

class BGSSleepDeprivationStage final : public HealthStageForm
{
public:
    static constexpr std::uint8_t kFormType = 120;
    static constexpr const char* kSignature = "SLPD";

    BGSSleepDeprivationStage() : HealthStageForm(kFormType, HealthStageFields{}) {}
    explicit BGSSleepDeprivationStage(HealthStageFields fields)
        : HealthStageForm(kFormType, std::move(fields))
    {
    }
};

// The factory entries: decode the record and construct the matching object in place.
FormBase* construct_radiation_stage_record(void* memory, const void* record, std::size_t recordBytes);
FormBase* construct_dehydration_stage_record(void* memory, const void* record, std::size_t recordBytes);
FormBase* construct_hunger_stage_record(void* memory, const void* record, std::size_t recordBytes);
FormBase* construct_sleep_deprivation_stage_record(void* memory, const void* record, std::size_t recordBytes);

// Registers types 90, 118, 119 and 120 with the factory. Safe to call more than once.
void register_health_stage_forms();
