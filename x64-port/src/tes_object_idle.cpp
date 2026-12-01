#include "tes_object_idle.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::int16_t read_s16(const std::uint8_t* data) noexcept
{
    return static_cast<std::int16_t>(read_u16(data));
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(IdleFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("IDLE ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

TESIdleForm::TESIdleForm(IdleFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), model_(std::move(fields.model)), data_(fields.data),
      parentIdle_(fields.parentIdle), previousIdle_(fields.previousIdle)
{
    set_form_type(kFormType);
}

IdleReferenceResolution TESIdleForm::resolve_references(const FormRegistry& registry)
{
    IdleReferenceResolution result;
    const auto section = data_.animationGroupSection & 0x3fu;
    if (section >= 8 && section != 20 && section != 21)
    {
        data_.animationGroupSection = static_cast<std::uint8_t>((data_.animationGroupSection & 0xc0u) | 7u);
        result.resetAnimationGroup = true;
    }
    if (parentIdle_ != 0 && registry.find_as<TESIdleForm>(parentIdle_) == nullptr)
    {
        parentIdle_ = 0;
        result.missingParent = true;
    }
    if (previousIdle_ != 0 && registry.find_as<TESIdleForm>(previousIdle_) == nullptr)
    {
        previousIdle_ = 0;
        result.missingPrevious = true;
    }
    return result;
}

IdleFields decode_idle(const std::uint8_t* payload, std::size_t size)
{
    IdleFields result;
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
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "OBND")
        {
            // LoadBoundData reads 12 bytes unconditionally; a shorter chunk is a malformed record, not a default.
            if (!require_size(result, "OBND", field.payloadSize, 12))
                return result;
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "MODL")
        {
            // MODT is a 24-byte-entry texture list and MODD/MOSD/MODS are model flags and the texture-swap list
            // (TESModel::LoadModelData); reading any of those as a string would overwrite the animation path.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // GetChunkData(&Data, 8) copies min(chunk, 8) into the member the constructor already defaults
            // (animationGroupSection = 7), so an empty chunk keeps 7 rather than zeroing it.
            IdleAnimationData block{};
            std::memcpy(&block, data, field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block));
            result.data = block;
        }
        else if (tag == "ANAM")
        {
            // One chunk carries both links that TESIdleForm::LoadForm reads through GetChunkData(&links, 8).
            if (!require_size(result, "ANAM", field.payloadSize, 8))
                return result;
            result.parentIdle = read_u32(data);
            result.previousIdle = read_u32(data + 4);
        }
        // CTDA is the PerkEntryConditionSet condition list and is skipped until that component is ported; everything
        // else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_idle_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_idle(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESIdleForm(std::move(fields));
}

void register_idle_form()
{
    register_form_constructor(72, sizeof(TESIdleForm), &construct_idle_record);
}
