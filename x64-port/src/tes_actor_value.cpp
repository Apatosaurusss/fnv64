#include "tes_actor_value.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

ActorValueInfo::ActorValueInfo(ActorValueFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)),
      description_(std::move(fields.description)), hasDescription_(fields.hasDescription),
      icon_(std::move(fields.icon)), abbreviation_(std::move(fields.abbreviation)), data_(std::move(fields.data))
{
    set_form_type(kFormType);
}

void ActorValueInfo::reset() noexcept
{
    editorId_.clear();
    fullName_.clear();
    description_.clear();
    hasDescription_ = false;
    icon_.clear();
    abbreviation_.clear();
    data_ = ActorValueData{};
}

void ActorValueInfo::assign(const ActorValueFields& fields)
{
    editorId_ = fields.editorId;
    fullName_ = fields.fullName;
    description_ = fields.description;
    hasDescription_ = fields.hasDescription;
    icon_ = fields.icon;
    abbreviation_ = fields.abbreviation;
    data_ = fields.data;
}

ActorValueFields decode_actor_value(const std::uint8_t* payload, std::size_t size)
{
    ActorValueFields result;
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
            // TESBoundObject::LoadBoundData reads 12 bytes unconditionally; AVIF has no bound-data member to store,
            // but a short chunk is still malformed rather than a default.
            if (field.payloadSize < 12)
            {
                result.error = "AVIF OBND is shorter than 12 bytes";
                return result;
            }
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DESC")
        {
            // The reference stores TESFile::GetOffset() and resolves the text later. The payload decoder sees the
            // chunk bytes themselves, so it keeps those with the presence marker.
            result.hasDescription = true;
            result.description = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ICON")
        {
            result.icon = read_c_string(data, field.payloadSize);
            if (!result.icon.empty() && result.icon.front() == '\\')
                result.icon.erase(0, 1);
        }
        else if (tag == "ANAM")
        {
            // An empty chunk clears the abbreviation, exactly like the reference's GetChunkSize() == 0 branch.
            result.abbreviation = read_c_string(data, field.payloadSize);
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_actor_value_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_actor_value(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) ActorValueInfo(std::move(fields));
}

void register_actor_value_form()
{
    register_form_constructor(ActorValueInfo::kFormType, sizeof(ActorValueInfo), &construct_actor_value_record);
}
