#include "tes_health_stage.hpp"

#include <algorithm>
#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_type.hpp"
#include "plugin_header.hpp"

// form_type.hpp puts RADS/DEHY/HUNG/SLPD at these indices; the factory table and the record readers must agree.
static_assert(form_type::from_signature(form_type::pack_signature("RADS")) == BGSRadiationStage::kFormType);
static_assert(form_type::from_signature(form_type::pack_signature("DEHY")) == BGSDehydrationStage::kFormType);
static_assert(form_type::from_signature(form_type::pack_signature("HUNG")) == BGSHungerStage::kFormType);
static_assert(form_type::from_signature(form_type::pack_signature("SLPD")) ==
              BGSSleepDeprivationStage::kFormType);

namespace
{
std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(HealthStageFields& result, const char* recordType, std::string_view tag, std::size_t actual,
                  std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string(recordType) + " " + std::string(tag) + " is shorter than " +
                   std::to_string(required) + " bytes";
    return false;
}

template <class T>
FormBase* construct_stage_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_health_stage(static_cast<const std::uint8_t*>(record), recordBytes, T::kSignature);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) T(std::move(fields));
}
} // namespace

std::uint32_t HealthStageData::stage_value() const noexcept
{
    return read_u32(wire.data());
}

FormId HealthStageData::spell_form_id() const noexcept
{
    return read_u32(wire.data() + 4);
}

HealthStageForm::HealthStageForm(std::uint8_t formType, HealthStageFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), data_(fields.data)
{
    set_form_type(formType);
}

HealthStageFields decode_health_stage(const std::uint8_t* payload, std::size_t size, const char* recordType)
{
    HealthStageFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            // GetChunkData(editorID, 0x200) truncates an oversized chunk to 0x1ff bytes plus a forced NUL.
            const std::size_t capped = field.payloadSize < 0x200 ? field.payloadSize : 0x1ff;
            result.editorId = read_c_string(data, capped);
        }
        else if (tag == "OBND")
        {
            // All four reference classes use TESForm::readOBNDSubRecord, which consumes 12 bytes.
            if (!require_size(result, recordType, tag, field.payloadSize, 12))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                const auto low = static_cast<std::uint16_t>(
                    static_cast<std::uint16_t>(data[axis * 2]) |
                    (static_cast<std::uint16_t>(data[axis * 2 + 1]) << 8));
                const auto high = static_cast<std::uint16_t>(
                    static_cast<std::uint16_t>(data[6 + axis * 2]) |
                    (static_cast<std::uint16_t>(data[6 + axis * 2 + 1]) << 8));
                result.bounds.min[axis] = static_cast<std::int16_t>(low);
                result.bounds.max[axis] = static_cast<std::int16_t>(high);
            }
            result.bounds.present = true;
        }
        else if (tag == "DATA")
        {
            // TESForm_LoadData copies min(chunkSize, 8) into the destination. The destination starts zeroed, so a
            // short chunk zero-fills the tail and an overlong chunk is truncated to the exact 8-byte width.
            const std::size_t copied =
                std::min<std::size_t>(field.payloadSize, HealthStageData::kWireSize);
            if (copied != 0)
                std::memcpy(result.data.wire.data(), data, copied);
        }
        // Unknown tags are ignored, matching each stage Load's switch (no default case).
    }
    return result;
}

FormBase* construct_radiation_stage_record(void* memory, const void* record, std::size_t recordBytes)
{
    return construct_stage_record<BGSRadiationStage>(memory, record, recordBytes);
}

FormBase* construct_dehydration_stage_record(void* memory, const void* record, std::size_t recordBytes)
{
    return construct_stage_record<BGSDehydrationStage>(memory, record, recordBytes);
}

FormBase* construct_hunger_stage_record(void* memory, const void* record, std::size_t recordBytes)
{
    return construct_stage_record<BGSHungerStage>(memory, record, recordBytes);
}

FormBase* construct_sleep_deprivation_stage_record(void* memory, const void* record, std::size_t recordBytes)
{
    return construct_stage_record<BGSSleepDeprivationStage>(memory, record, recordBytes);
}

void register_health_stage_forms()
{
    register_form_constructor(BGSRadiationStage::kFormType, sizeof(BGSRadiationStage),
                              &construct_radiation_stage_record);
    register_form_constructor(BGSDehydrationStage::kFormType, sizeof(BGSDehydrationStage),
                              &construct_dehydration_stage_record);
    register_form_constructor(BGSHungerStage::kFormType, sizeof(BGSHungerStage),
                              &construct_hunger_stage_record);
    register_form_constructor(BGSSleepDeprivationStage::kFormType, sizeof(BGSSleepDeprivationStage),
                              &construct_sleep_deprivation_stage_record);
}
