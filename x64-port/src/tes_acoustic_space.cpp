#include "tes_acoustic_space.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_flags.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_region.hpp"
#include "tes_sound.hpp"

namespace
{
// TESFile::GetChunkData writes only the bytes the chunk actually holds; the rest of the destination keeps whatever
// the caller put there. The port reads through these helpers so the remaining bytes are zero, matching the
// reference's zero-initialised locals instead of leaving them indeterminate.
std::uint16_t read_u16(const std::uint8_t* data, std::size_t available) noexcept
{
    std::uint16_t value = 0;
    if (available > 0)
        value = data[0];
    if (available > 1)
        value |= static_cast<std::uint16_t>(data[1]) << 8;
    return value;
}

std::uint32_t read_u32(const std::uint8_t* data, std::size_t available) noexcept
{
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4 && index < available; ++index)
        value |= static_cast<std::uint32_t>(data[index]) << (index * 8);
    return value;
}

// Sign-extension without relying on the implementation-defined uint -> int narrowing.
std::int16_t read_s16(const std::uint8_t* data, std::size_t available) noexcept
{
    const auto bits = read_u16(data, available);
    return bits <= 0x7fffu ? static_cast<std::int16_t>(bits)
                           : static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
}

// The OBND corners may lie past a short chunk; only form a pointer while the offset is inside the payload.
std::int16_t read_s16_at(const std::uint8_t* data, std::size_t available, std::size_t offset) noexcept
{
    return offset < available ? read_s16(data + offset, available - offset) : 0;
}

// WNAM is an int in the reference (iWallaPop at +0x50); copy the bits so a value with the sign bit set is not
// implementation-defined.
std::int32_t read_s32(const std::uint8_t* data, std::size_t available) noexcept
{
    const auto bits = read_u32(data, available);
    std::int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

BGSAcousticSpace::BGSAcousticSpace(AcousticSpaceFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), dawnSound_(fields.dawnSound),
      noonSound_(fields.noonSound), duskSound_(fields.duskSound), nightSound_(fields.nightSound),
      wallaSound_(fields.wallaSound), wallaPop_(fields.wallaPop), region_(fields.region),
      environmentType_(fields.environmentType), interior_(fields.interior)
{
    set_form_type(kFormType);
}

AcousticSpaceInitResult BGSAcousticSpace::init_item(FormRegistry& registry)
{
    AcousticSpaceInitResult result;
    if (form_flags::has(form_flags(), form_flags::Flag::Initialized))
    {
        result.alreadyInitialized = true;
        return result;
    }
    if (const auto handle = registry.handle_of(form_id()); handle && registry.get(*handle) != this)
    {
        result.error = "ASPC FormID resolves to a different live object";
        return result;
    }

    FormId* sounds[] = {&dawnSound_, &noonSound_, &duskSound_, &nightSound_, &wallaSound_};
    for (auto* id : sounds)
        if (*id != 0 && registry.find_as<TESSound>(*id) == nullptr)
        {
            *id = 0;
            ++result.missingSounds;
        }
    if (region_ != 0 && registry.find_as<TESRegion>(region_) == nullptr)
    {
        region_ = 0;
        result.missingRegion = true;
    }

    const auto initializedFlags = form_flags() | form_flags::bit(form_flags::Flag::Initialized);
    if (const auto handle = registry.handle_of(form_id()))
    {
        if (!registry.set_flags(*handle, initializedFlags))
        {
            result.error = "ASPC initialization flag could not be synchronized with the registry";
            return result;
        }
    }
    else
        set_form_flags(initializedFlags);
    return result;
}

AcousticSpaceFields decode_acoustic_space(const std::uint8_t* payload, std::size_t size)
{
    AcousticSpaceFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // Load's m_uiSoundEntryCount: every SNAM advances it, and entries past the fifth fall back to the dawn slot.
    std::size_t soundCount = 0;
    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;
        const auto available = static_cast<std::size_t>(field.payloadSize);

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, available);
        }
        else if (tag == "OBND")
        {
            // readOBNDSubRecord reads 12 bytes into two ShortPoint3s; a short chunk zero-fills the rest.
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] =
                    read_s16_at(data, available, static_cast<std::size_t>(axis * 2));
                result.bounds.max[axis] =
                    read_s16_at(data, available, static_cast<std::size_t>(6 + axis * 2));
            }
            result.bounds.present = true;
        }
        else if (tag == "SNAM")
        {
            const auto sound = read_u32(data, available);
            switch (soundCount)
            {
            case 1:
                result.noonSound = sound;
                break;
            case 2:
                result.duskSound = sound;
                break;
            case 3:
                result.nightSound = sound;
                break;
            case 4:
                result.wallaSound = sound;
                break;
            default:   // first entry and everything past the fifth, as the reference's else branch
                result.dawnSound = sound;
                break;
            }
            ++soundCount;
        }
        else if (tag == "WNAM")
        {
            result.wallaPop = read_s32(data, available);
        }
        else if (tag == "RDAT")
        {
            result.region = read_u32(data, available);
        }
        else if (tag == "ANAM")
        {
            result.environmentType = static_cast<CellEnvironmentType>(read_u32(data, available));
        }
        else if (tag == "INAM")
        {
            // Load compares the word with zero: 0 means exterior, anything else means interior.
            result.interior = read_u32(data, available) != 0;
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_acoustic_space_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_acoustic_space(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSAcousticSpace(std::move(fields));
}

void register_acoustic_space_form()
{
    register_form_constructor(BGSAcousticSpace::kFormType, sizeof(BGSAcousticSpace),
                              &construct_acoustic_space_record);
}
