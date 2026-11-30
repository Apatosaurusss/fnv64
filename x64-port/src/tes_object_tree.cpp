#include "tes_object_tree.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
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

float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof value);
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

TESObjectTREE::TESObjectTREE(TreeFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), icon_(std::move(fields.icon)), seeds_(std::move(fields.seeds)),
      data_(fields.data), billboardSize_(fields.billboardSize)
{
    set_form_type(kFormType);
}

TreeFields decode_tree(const std::uint8_t* payload, std::size_t size)
{
    TreeFields result;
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
            if (field.payloadSize < 12)
            {
                result.error = "TREE OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MODL")
        {
            // MODL is the SpeedTree .spt path. MODT is the model's texture list, not a path (TESModel::LoadModelData),
            // so it is left alone; reading it as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ICON")
        {
            // TESTexture::ReadTextureData (called for CHUNK_ID_ICON_ID) reads one path.
            result.icon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SNAM")
        {
            // LoadForm treats a chunk whose size is not a multiple of four as unreadable and skips it. The port keeps
            // every value, in file order, because GetRandomSeed/GetIndexForSeed address SeedArray by position.
            if (field.payloadSize % sizeof(std::uint32_t) != 0)
            {
                result.error = "TREE SNAM is not a multiple of 4 bytes";
                return result;
            }
            const auto count = field.payloadSize / sizeof(std::uint32_t);
            result.seeds.resize(count);
            for (std::size_t seed = 0; seed < count; ++seed)
                result.seeds[seed] = read_u32(data + seed * sizeof(std::uint32_t));
        }
        else if (tag == "CNAM")
        {
            // The reference requires exactly sizeof(TreeRecordData); a short chunk cannot fill the block.
            if (field.payloadSize < sizeof(TreeRecordData))
            {
                result.error = "TREE CNAM is shorter than 32 bytes";
                return result;
            }
            result.data.firstRecordValue = read_f32(data + 0x00);
            result.data.fiveFloatEndianRecord = read_f32(data + 0x04);
            result.data.shadowParameters = read_f32(data + 0x08);
            result.data.fourthShadowValue = read_f32(data + 0x0c);
            result.data.treeVisualSettings = read_f32(data + 0x10);
            result.data.shadowRadius = static_cast<std::int32_t>(read_u32(data + 0x14));
            result.data.rustleMagnitude = read_f32(data + 0x18);
            result.data.rustleSpeed = read_f32(data + 0x1c);
            // LoadForm replaces a negative radius with 128 after decrypting the chunk.
            if (result.data.shadowRadius < 0)
                result.data.shadowRadius = 128;
        }
        else if (tag == "BNAM")
        {
            // NiPoint2 is two floats; the reference requires exactly that, and a shorter chunk cannot fill it.
            if (field.payloadSize < 2 * sizeof(float))
            {
                result.error = "TREE BNAM is shorter than 8 bytes";
                return result;
            }
            result.billboardSize[0] = read_f32(data + 0);
            result.billboardSize[1] = read_f32(data + sizeof(float));
        }
        // DEST/DSTD are skipped until BGSDestructibleObjectForm is ported, MODT/MODD/MOSD/MODS are model data rather
        // than paths, and everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_tree_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_tree(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectTREE(std::move(fields));
}

void register_tree_form()
{
    register_form_constructor(37, sizeof(TESObjectTREE), &construct_tree_record);
}
