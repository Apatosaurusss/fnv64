#include "tes_class.hpp"

#include <algorithm>
#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

void write_u32(std::uint8_t* data, std::uint32_t value) noexcept
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        data[shift / 8] = static_cast<std::uint8_t>(value >> shift);
}

std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

std::int32_t read_i32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    std::int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void read_current_data(const std::uint8_t* bytes, ClassData& data) noexcept
{
    for (std::size_t i = 0; i < data.taggedSkills.size(); ++i)
        data.taggedSkills[i] = read_i32(bytes + i * 4);
    data.flags = bytes[16];
    data.services = read_i32(bytes + 20);
    data.trainingSkill = bytes[24];
    data.trainingLevel = bytes[25];
}

void read_legacy_data(const std::uint8_t* bytes, ClassData& data) noexcept
{
    for (std::size_t i = 0; i < 3; ++i)
        data.taggedSkills[i] = read_i32(bytes + i * 4);
    data.flags = bytes[12];
    data.services = read_i32(bytes + 16);
    data.trainingSkill = bytes[20];
    data.trainingLevel = bytes[21];
}
} // namespace

std::vector<std::uint8_t> encode_class_save_data(const ClassData& data, std::uint32_t changeFlags)
{
    std::vector<std::uint8_t> result;
    if ((changeFlags & kClassSkillsChangeMask) == 0)
        return result;
    result.reserve(16);
    for (const auto skill : data.taggedSkills)
        append_u32(result, static_cast<std::uint32_t>(skill));
    return result;
}

bool apply_class_save_data(ClassData& data, const std::uint8_t* bytes, std::size_t size, std::size_t& cursor,
                           std::uint32_t changeFlags) noexcept
{
    if ((changeFlags & kClassSkillsChangeMask) == 0)
        return true;
    constexpr std::size_t kBytes = 4 * sizeof(std::uint32_t);
    if (bytes == nullptr || cursor > size || size - cursor < kBytes)
        return false;

    auto decoded = data.taggedSkills;
    for (std::size_t i = 0; i < decoded.size(); ++i)
        decoded[i] = read_i32(bytes + cursor + i * sizeof(std::uint32_t));
    data.taggedSkills = decoded;
    cursor += kBytes;
    return true;
}

TESClass::TESClass(ClassFields fields)
    : fullName_(std::move(fields.fullName)), icon_(std::move(fields.icon)), hasDescription_(fields.hasDescription),
      data_(fields.data), attributes_(fields.attributes)
{
    set_form_type(kFormType);
}

ClassFields decode_class(const std::uint8_t* payload, std::size_t size)
{
    ClassFields result;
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
            result.editorId = read_c_string(data, field.payloadSize);
        else if (tag == "OBND")
        {
            // TESClass forwards this to TESForm::readOBNDSubRecord; its data is not an x64 class member.
            if (field.payloadSize < 12)
            {
                result.error = "CLAS OBND is shorter than 12 bytes";
                return result;
            }
        }
        else if (tag == "FULL")
            result.fullName = read_c_string(data, field.payloadSize);
        else if (tag == "DESC")
            result.hasDescription = true;
        else if (tag == "ICON")
            result.icon = read_c_string(data, field.payloadSize);
        else if (tag == "ATTR")
        {
            if (field.payloadSize < result.attributes.size())
            {
                result.error = "CLAS ATTR is shorter than 7 bytes";
                return result;
            }
            const auto copied = field.payloadSize > result.attributes.size() ? result.attributes.size() - 1
                                                                             : result.attributes.size();
            std::copy_n(data, copied, result.attributes.begin());
            if (field.payloadSize > result.attributes.size())
                result.attributes.back() = 0;
        }
        else if (tag == "DATA")
        {
            // TESClass::Load uses GetDataSizeAdjustment()==7 (TESAttributes) in ReadTypedData. A 35-byte block is
            // the current 28-byte ClassData plus attributes; 31 bytes is the legacy 24-byte block plus attributes.
            // Bare 24-byte DATA uses the older three-skill shape; bare 28-byte DATA uses the current shape.
            if (field.payloadSize == 35)
            {
                read_current_data(data, result.data);
                std::copy_n(data + 28, result.attributes.size(), result.attributes.begin());
            }
            else if (field.payloadSize == 31)
            {
                read_legacy_data(data, result.data);
                std::copy_n(data + 24, result.attributes.size(), result.attributes.begin());
            }
            else if (field.payloadSize == 24)
                read_legacy_data(data, result.data);
            else
            {
                // The reference fallback reads at most 28 bytes into constructor-initialized ClassData. GetChunkData
                // copies N bytes when size<=N; for larger chunks it copies N-1 and writes zero at byte N-1.
                std::array<std::uint8_t, 28> wire{};
                for (std::size_t i = 0; i < result.data.taggedSkills.size(); ++i)
                    write_u32(wire.data() + i * 4, static_cast<std::uint32_t>(result.data.taggedSkills[i]));
                wire[16] = result.data.flags;
                write_u32(wire.data() + 20, static_cast<std::uint32_t>(result.data.services));
                wire[24] = result.data.trainingSkill;
                wire[25] = result.data.trainingLevel;
                if (field.payloadSize > wire.size())
                {
                    std::copy_n(data, wire.size() - 1, wire.begin());
                    wire.back() = 0;
                }
                else if (field.payloadSize != 0)
                    std::copy_n(data, field.payloadSize, wire.begin());
                read_current_data(wire.data(), result.data);
            }
        }
        // TESClass::Load has no default case; other tags are ignored.
    }
    return result;
}

FormBase* construct_class_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_class(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESClass(std::move(fields));
}

void register_class_form()
{
    register_form_constructor(TESClass::kFormType, sizeof(TESClass), &construct_class_record);
}
