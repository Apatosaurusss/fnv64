#include "tes_race.hpp"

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

std::int8_t read_i8(const std::uint8_t* data) noexcept
{
    std::int8_t value = 0;
    std::memcpy(&value, data, sizeof(value));
    return value;
}

float read_f32(const std::uint8_t* data) noexcept
{
    float value = 0.0f;
    std::memcpy(&value, data, sizeof(value));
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

void read_race_data(const std::uint8_t* data, RaceData& out) noexcept
{
    for (std::size_t index = 0; index < out.skillBonuses.size(); ++index)
    {
        out.skillBonuses[index].skill = read_i8(data + index * 2);
        out.skillBonuses[index].bonus = read_i8(data + index * 2 + 1);
    }
    out.maleHeight = read_f32(data + 16);
    out.femaleHeight = read_f32(data + 20);
    out.maleWeight = read_f32(data + 24);
    out.femaleWeight = read_f32(data + 28);
    out.flags = read_u32(data + 32);
}

// HNAM/ENAM: the reference ignores the chunk outright when its size is not a multiple of four, then keeps the entries it
// can resolve through the form table. A data class has no form table, so the raw FormIDs are kept in record order.
void append_form_ids(const std::uint8_t* data, std::size_t size, std::vector<FormId>& out)
{
    if (size % 4 != 0)
        return;
    for (std::size_t offset = 0; offset < size; offset += 4)
        out.push_back(read_u32(data + offset));
}

// NAM0/NAM1 select the head (eight-index) or body (three-index) section, MNAM/FNAM select the sex and INDX selects the
// part. Only part 0 of each section/sex pair is kept, so this returns the one path a MODL chunk updates.
std::string& model_path(RaceFields& fields, bool headSection, int sex) noexcept
{
    if (headSection)
        return sex == 0 ? fields.maleHeadModel : fields.femaleHeadModel;
    return sex == 0 ? fields.maleBodyModel : fields.femaleBodyModel;
}
} // namespace

TESRace::TESRace(RaceFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), data_(fields.data),
      maleVoice_(fields.maleVoice), femaleVoice_(fields.femaleVoice), maleHairStyle_(fields.maleHairStyle),
      femaleHairStyle_(fields.femaleHairStyle), hair_(std::move(fields.hair)), eyes_(std::move(fields.eyes)),
      maleHeadModel_(std::move(fields.maleHeadModel)), femaleHeadModel_(std::move(fields.femaleHeadModel)),
      maleBodyModel_(std::move(fields.maleBodyModel)), femaleBodyModel_(std::move(fields.femaleBodyModel))
{
    set_form_type(kFormType);
}

RaceFields decode_race(const std::uint8_t* payload, std::size_t size)
{
    RaceFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // TESRace::Load starts at isex = 0, ipart = 0 and bfacepart = false, so a MODL before the first section marker goes
    // to the body part-0 slot, exactly as the reference's initial state does. NAM2 only shifts indices above 1, which
    // this data class drops.
    bool headSection = false;
    std::uint32_t part = 0;
    int sex = 0;

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            if (field.payloadSize < kRaceDataBytes)
            {
                result.error = "RACE DATA is shorter than 36 bytes";
                return result;
            }
            read_race_data(data, result.data);
        }
        else if (tag == "VTCK")
        {
            // Eight bytes hold the two voice FormIDs. A four-byte chunk makes the reference reseat the engine's global
            // default voice types without reading it, and any other length is ignored; both leave the 0 default here.
            if (field.payloadSize == 8)
            {
                result.maleVoice = read_u32(data);
                result.femaleVoice = read_u32(data + 4);
            }
        }
        else if (tag == "DNAM")
        {
            if (field.payloadSize < 8)
            {
                result.error = "RACE DNAM is shorter than 8 bytes";
                return result;
            }
            result.maleHairStyle = read_u32(data);
            result.femaleHairStyle = read_u32(data + 4);
        }
        else if (tag == "HNAM")
        {
            append_form_ids(data, field.payloadSize, result.hair);
        }
        else if (tag == "ENAM")
        {
            append_form_ids(data, field.payloadSize, result.eyes);
        }
        else if (tag == "NAM0")
        {
            headSection = true;
        }
        else if (tag == "NAM1")
        {
            headSection = false;
        }
        else if (tag == "MNAM")
        {
            sex = 0;
        }
        else if (tag == "FNAM")
        {
            sex = 1;
        }
        else if (tag == "INDX")
        {
            if (field.payloadSize < 4)
            {
                result.error = "RACE INDX is shorter than 4 bytes";
                return result;
            }
            part = read_u32(data);
        }
        else if (tag == "MODL")
        {
            if (part == 0)
                model_path(result, headSection, sex) = read_c_string(data, field.payloadSize);
        }
        // Everything else is ignored: OBND, DESC, SPEL, XNAM, ONAM, YNAM, CNAM, PNAM, UNAM, ATTR, FGGS/FGGA/FGTS,
        // SNAM, NAM2, ICON/MICO, the per-part texture/model chunks and all parts other than 0.
    }
    return result;
}

FormBase* construct_race_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_race(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESRace(std::move(fields));
}

void register_race_form()
{
    register_form_constructor(TESRace::kFormType, sizeof(TESRace), &construct_race_record);
}
