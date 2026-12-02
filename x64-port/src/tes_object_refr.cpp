#include "tes_object_refr.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string_view>

#include "form_factory.hpp"
#include "form_flags.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"

namespace
{
constexpr float kTwoPi = 6.28318530717958647692f;

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    static_assert(sizeof(value) == sizeof(bits));
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::uint32_t read_chunk_u32(const std::uint8_t* data, std::size_t size) noexcept
{
    // ExtraDataList::Load calls ReadChunkInt into zero-initialized locals. GetChunkData copies short chunks into
    // those locals and, for oversized chunks, copies three bytes then terminates the fourth byte with zero.
    std::uint8_t bytes[4]{};
    const std::size_t count = size > sizeof(bytes) ? sizeof(bytes) - 1 : size;
    if (count != 0)
        std::memcpy(bytes, data, count);
    return read_u32(bytes);
}

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

RefrFields decode_refr(const std::uint8_t* payload, std::size_t size)
{
    RefrFields result;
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
            if (field.payloadSize < 12)
            {
                result.error = "REFR OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                const auto low = static_cast<std::uint16_t>(data[axis * 2]) |
                                 (static_cast<std::uint16_t>(data[axis * 2 + 1]) << 8);
                const auto high = static_cast<std::uint16_t>(data[6 + axis * 2]) |
                                  (static_cast<std::uint16_t>(data[6 + axis * 2 + 1]) << 8);
                result.bounds.min[axis] = static_cast<std::int16_t>(low);
                result.bounds.max[axis] = static_cast<std::int16_t>(high);
            }
            result.bounds.present = true;
        }
        else if (tag == "NAME")
        {
            if (field.payloadSize < 4)
            {
                result.error = "REFR NAME is shorter than 4 bytes";
                return result;
            }
            result.base = read_u32(data);
        }
        else if (tag == "DATA")
        {
            // 24 bytes: three floats of position, then three floats of rotation in radians. Not packed angles.
            if (field.payloadSize < 24)
            {
                result.error = "REFR DATA is shorter than 24 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.position[axis] = read_f32(data + axis * 4);
                result.rotation[axis] = read_f32(data + 12 + axis * 4);
            }
            result.hasTransform = true;
        }
        else if (tag == "XSCL")
        {
            // ReadID copies the raw float bits; the default is 1.0.
            if (field.payloadSize < 4)
            {
                result.error = "REFR XSCL is shorter than 4 bytes";
                return result;
            }
            result.scale = read_f32(data);
        }
        else if (tag == "XESP")
        {
            if (field.payloadSize >= 8)
            {
                result.enableParent = read_u32(data);
                result.enableParentFlags = data[4];
            }
        }
        else if (tag == "XOWN")
        {
            result.owner = read_chunk_u32(data, field.payloadSize);
            result.hasOwner = true;
        }
        else if (tag == "XRNK")
        {
            const auto bits = read_chunk_u32(data, field.payloadSize);
            std::memcpy(&result.factionRank, &bits, sizeof(bits));
            result.hasFactionRank = true;
        }
        // Every other tag is ExtraDataList's (XTEL, XLOC, XOWN, XRGD, XTRG, XPRD, ...), not a reference field.
    }
    return result;
}

void TESObjectREFR::normalise(float* position, float* rotation) noexcept
{
    for (int axis = 0; axis < 3; ++axis)
    {
        if (!std::isfinite(position[axis]))
            position[axis] = 0.0f;
        if (!std::isfinite(rotation[axis]))
            rotation[axis] = 0.0f;
    }
    // InitItem wraps Z into one turn.
    rotation[2] = std::fmod(rotation[2], kTwoPi);
}

TESObjectREFR::TESObjectREFR(RefrFields fields)
    : bounds_(fields.bounds), base_(fields.base), hasTransform_(fields.hasTransform), scale_(fields.scale),
      enableParent_(fields.enableParent), enableParentFlags_(fields.enableParentFlags), owner_(fields.owner),
      hasOwner_(fields.hasOwner), factionRank_(fields.factionRank), hasFactionRank_(fields.hasFactionRank)
{
    set_form_type(58);
    for (int axis = 0; axis < 3; ++axis)
    {
        position_[axis] = fields.position[axis];
        rotation_[axis] = fields.rotation[axis];
    }
    normalise(position_, rotation_);
}

void TESObjectREFR::reset() noexcept
{
    bounds_ = BoundVolume{};
    base_ = 0;
    hasTransform_ = false;
    for (int axis = 0; axis < 3; ++axis)
        position_[axis] = rotation_[axis] = 0.0f;
    scale_ = 1.0f;
    enableParent_ = 0;
    enableParentFlags_ = 0;
    owner_ = 0;
    hasOwner_ = false;
    factionRank_ = 0;
    hasFactionRank_ = false;
}

void TESObjectREFR::assign(const RefrFields& fields)
{
    bounds_ = fields.bounds;
    base_ = fields.base;
    hasTransform_ = fields.hasTransform;
    for (int axis = 0; axis < 3; ++axis)
    {
        position_[axis] = fields.position[axis];
        rotation_[axis] = fields.rotation[axis];
    }
    scale_ = fields.scale;
    enableParent_ = fields.enableParent;
    enableParentFlags_ = fields.enableParentFlags;
    owner_ = fields.owner;
    hasOwner_ = fields.hasOwner;
    factionRank_ = fields.factionRank;
    hasFactionRank_ = fields.hasFactionRank;
    normalise(position_, rotation_);
}

void TESObjectREFR::apply_save_state(const RefrSaveState& state) noexcept
{
    if (state.formFlags)
        set_form_flags((form_flags() & ~form_flags::kReferenceSaveMask) |
                       (*state.formFlags & form_flags::kReferenceSaveMask));
    if (state.scale)
    {
        // TESObjectREFR::SetScale formats to two decimals, parses again, then clamps to [0.01, 10].
        char text[32]{};
        std::snprintf(text, sizeof(text), "%.2f", static_cast<double>(*state.scale));
        scale_ = std::strtof(text, nullptr);
        if (scale_ < 0.01f)
            scale_ = 0.01f;
        if (scale_ > 10.0f)
            scale_ = 10.0f;
    }
}

FormBase* TESObjectREFR::resolve_owner(const FormRegistry& registry) const
{
    return hasOwner_ ? registry.find(owner_) : nullptr;
}

FormBase* TESObjectREFR::resolve_base(const FormRegistry& registry) const
{
    return base_ != 0 ? registry.find_bound_object(base_) : nullptr;
}

FormBase* construct_refr_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_refr(static_cast<const std::uint8_t*>(record), recordBytes);
    // Load returns base != 0 for a normal reference. A zero-length record is a deleted tombstone: the engine registers
    // the id with no base and no cell membership, so it must construct here rather than be rejected.
    if (!fields.error.empty())
        return nullptr;
    if (fields.base == 0 && recordBytes != 0)
        return nullptr;
    return new (memory) TESObjectREFR(std::move(fields));
}

void register_refr_form()
{
    register_object_constructor(58, sizeof(TESObjectREFR), &construct_refr_record);
}
