#include "tes_impact_data.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_flags.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_sound.hpp"
#include "tes_texture_set.hpp"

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

// The reference reaches its floats through unaligned 32-bit loads, so the bit pattern is copied rather than aliased.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Chunk consumers take a C string: the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(ImpactFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("IPCT ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

// The current DATA block (form version >= 10), 0x18 bytes at the offsets documented in the header.
ImpactData decode_data(const std::uint8_t* data) noexcept
{
    ImpactData result;
    result.effectDuration = read_f32(data + 0x00);
    result.orientation = read_u32(data + 0x04);
    result.angleThreshold = read_f32(data + 0x08);
    result.placementRadius = read_f32(data + 0x0c);
    result.soundLevel = read_u32(data + 0x10);
    result.flags = data[0x14];
    result.padding = {data[0x15], data[0x16], data[0x17]};
    return result;
}

// The legacy DATA block (form version < 10), 0x38 bytes. Load zeroes Data, copies five scalars into it and copies the
// decal fields into DData, so both the block and the decal record are updated from this layout.
void decode_old_data(const std::uint8_t* data, ImpactFields& result) noexcept
{
    result.data = ImpactData{};
    result.data.effectDuration = read_f32(data + 0x04);
    result.data.orientation = read_u32(data + 0x0c);
    result.data.angleThreshold = read_f32(data + 0x28);
    result.data.placementRadius = read_f32(data + 0x2c);
    result.data.soundLevel = read_u32(data + 0x34);

    result.decal.decalMinWidth = read_f32(data + 0x00);
    result.decal.decalMaxWidth = read_f32(data + 0x14);
    result.decal.decalMinHeight = read_f32(data + 0x1c);
    result.decal.decalMaxHeight = read_f32(data + 0x20);
    result.decal.projectionDepth = read_f32(data + 0x18);
    result.decal.shininess = read_f32(data + 0x24);
    result.decal.parallaxScale = read_f32(data + 0x08);
    result.decal.parallaxPasses = data[0x11];
    result.decal.flags = data[0x10];
    result.decal.color = read_u32(data + 0x30);
}

// DODT, 0x24 bytes: DecalData::Load reads sizeof(DecalData::DataRecordView) in one call.
ImpactDecalData decode_decal(const std::uint8_t* data) noexcept
{
    ImpactDecalData result;
    result.decalMinWidth = read_f32(data + 0x00);
    result.decalMaxWidth = read_f32(data + 0x04);
    result.decalMinHeight = read_f32(data + 0x08);
    result.decalMaxHeight = read_f32(data + 0x0c);
    result.projectionDepth = read_f32(data + 0x10);
    result.shininess = read_f32(data + 0x14);
    result.parallaxScale = read_f32(data + 0x18);
    result.parallaxPasses = data[0x1c];
    result.flags = data[0x1d];
    result.padding = {data[0x1e], data[0x1f]};
    result.color = read_u32(data + 0x20);
    return result;
}
} // namespace

BGSImpactData::BGSImpactData(ImpactFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      data_(fields.data), decal_(fields.decal), decalTextureSet_(fields.decalTextureSet),
      impactSound_(fields.impactSound), secondarySound_(fields.secondarySound), hasData_(fields.hasData),
      hasDecal_(fields.hasDecal)
{
    set_form_type(kFormType);
}

ImpactInitResult BGSImpactData::init_item(FormRegistry& registry)
{
    ImpactInitResult result;
    if (form_flags::has(form_flags(), form_flags::Flag::Initialized))
    {
        result.alreadyInitialized = true;
        return result;
    }
    if (const auto handle = registry.handle_of(form_id()); handle && registry.get(*handle) != this)
    {
        result.error = "IPCT FormID resolves to a different live object";
        return result;
    }

    auto* textureSet = decalTextureSet_ == 0 ? nullptr : registry.find_as<TESTextureSet>(decalTextureSet_);
    if (decalTextureSet_ != 0 && !textureSet)
    {
        decalTextureSet_ = 0;
        result.missingTextureSet = true;
    }
    if (impactSound_ != 0 && !registry.find_as<TESSound>(impactSound_))
    {
        impactSound_ = 0;
        result.missingImpactSound = true;
    }
    if (secondarySound_ != 0 && !registry.find_as<TESSound>(secondarySound_))
    {
        secondarySound_ = 0;
        result.missingSecondarySound = true;
    }

    if ((data_.flags & kImpactFlagUseTextureSetDecalData) != 0)
    {
        if (textureSet)
        {
            const auto& source = textureSet->decal();
            decal_ = {source.decalMinWidth, source.decalMaxWidth, source.decalMinHeight, source.decalMaxHeight,
                      source.projectionDepth, source.shininess, source.parallaxScale, source.parallaxPasses,
                      source.flags, source.padding, source.color};
            result.copiedTextureSetDecal = true;
        }
        else
        {
            decal_ = ImpactDecalData{};
            result.usedDefaultDecal = true;
        }
    }

    const auto initializedFlags = form_flags() | form_flags::bit(form_flags::Flag::Initialized);
    if (const auto handle = registry.handle_of(form_id()))
    {
        if (!registry.set_flags(*handle, initializedFlags))
        {
            result.error = "IPCT initialization flag could not be synchronized with the registry";
            return result;
        }
    }
    else
        set_form_flags(initializedFlags);
    return result;
}

ImpactFields decode_impact(const std::uint8_t* payload, std::size_t size)
{
    ImpactFields result;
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
            // LoadBoundData reads 12 bytes unconditionally; a shorter chunk is malformed, not a default.
            if (!require_size(result, tag, field.payloadSize, 12))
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
            // MODT is the 24-byte-entry model texture list, not the model path; it is skipped until the TESModel
            // consumer exists. Reading it as a string would overwrite MODL.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Load branches on GetFormVersion(): below 10 it reads the 0x38-byte old block and copies its decal fields
            // into DData, otherwise it reads the 0x18-byte current block. The port has no record version, so the exact
            // legacy length selects that branch. Anything else must supply the current block; a short chunk would leave
            // fields the reference still reads, so reject it instead of defaulting.
            if (field.payloadSize == ImpactOldData::kSize)
            {
                decode_old_data(data, result);
                result.hasDecal = true;
            }
            else
            {
                if (!require_size(result, tag, field.payloadSize, ImpactData::kSize))
                    return result;
                result.data = decode_data(data);
            }
            result.hasData = true;
        }
        else if (tag == "DODT")
        {
            // DecalData::Load consumes the fixed 0x24-byte record in one read.
            if (!require_size(result, tag, field.payloadSize, ImpactDecalData::kSize))
                return result;
            result.decal = decode_decal(data);
            result.hasDecal = true;
        }
        else if (tag == "DNAM")
        {
            // Decal texture set (BGSTextureSet); InitItem resolves it and copies its DecalData.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint32_t)))
                return result;
            result.decalTextureSet = read_u32(data);
        }
        else if (tag == "SNAM")
        {
            // Primary impact sound (pSound1).
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint32_t)))
                return result;
            result.impactSound = read_u32(data);
        }
        else if (tag == "NAM1")
        {
            // Secondary impact sound (pSound2).
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint32_t)))
                return result;
            result.secondarySound = read_u32(data);
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_impact_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_impact(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSImpactData(std::move(fields));
}

void register_impact_form()
{
    register_form_constructor(BGSImpactData::kFormType, sizeof(BGSImpactData), &construct_impact_record);
}
