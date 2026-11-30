#include "tes_object_stat.hpp"
#include "tes_object_acti.hpp"
#include "tes_object_ammo.hpp"
#include "tes_object_ammo_effect.hpp"
#include "tes_object_book.hpp"
#include "tes_object_cell.hpp"
#include "tes_object_cont.hpp"
#include "tes_object_clot.hpp"
#include "tes_object_flor.hpp"
#include "tes_object_flst.hpp"
#include "tes_object_mstt.hpp"
#include "tes_object_refr.hpp"
#include "tes_object_term.hpp"
#include "tes_grass.hpp"
#include "tes_object_tree.hpp"
#include "tes_object_door.hpp"
#include "tes_global.hpp"
#include "tes_eyes.hpp"
#include "tes_furniture.hpp"
#include "tes_menu_icon.hpp"
#include "tes_voice_type.hpp"
#include "tes_class.hpp"
#include "tes_object_key.hpp"
#include "tes_object_ligh.hpp"
#include "tes_object_misc.hpp"

#include <cmath>
#include <cstring>
#include <new>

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

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool is_model_tag(std::string_view tag) noexcept
{
    // Only MODL is a path. MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the
    // count-prefixed texture-swap list (0x0051b280). Reading any of those as a string would overwrite the model.
    return tag == "MODL";
}
} // namespace

float BoundVolume::radius() const noexcept
{
    const double dx = static_cast<double>(max[0]) - static_cast<double>(min[0]);
    const double dy = static_cast<double>(max[1]) - static_cast<double>(min[1]);
    const double dz = static_cast<double>(max[2]) - static_cast<double>(min[2]);
    return static_cast<float>(0.5 * std::sqrt(dx * dx + dy * dy + dz * dz));
}

TESObjectSTAT::TESObjectSTAT(StatFields fields)
    : model_(std::move(fields.model)), bounds_(fields.bounds),
      passThroughSoundIndex_(fields.passThroughSoundIndex), randomSound_(fields.randomSound)
{
    set_form_type(kFormType);
}

void TESObjectSTAT::reset() noexcept
{
    model_.clear();
    bounds_ = {};
    passThroughSoundIndex_ = 0xff;
    randomSound_ = 0;
}

void TESObjectSTAT::assign(const StatFields& fields)
{
    model_ = fields.model;
    bounds_ = fields.bounds;
    passThroughSoundIndex_ = fields.passThroughSoundIndex;
    randomSound_ = fields.randomSound;
}

StatFields decode_stat(const std::uint8_t* payload, std::size_t size)
{
    StatFields result;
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
                result.error = "STAT OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (is_model_tag(tag))
        {
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "BRUS")
        {
            if (field.payloadSize >= 4)
            {
                const auto soundIndex = read_u32(data);
                result.passThroughSoundIndex = static_cast<std::uint8_t>(soundIndex > 10 ? 0xff : soundIndex);
            }
        }
        else if (tag == "RNAM")
        {
            if (field.payloadSize >= 4)
                result.randomSound = read_u32(data);
        }
        // Everything else is ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_stat_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_stat(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectSTAT(std::move(fields));
}

void register_builtin_forms()
{
    register_form_constructor(32, sizeof(TESObjectSTAT), &construct_stat_record);
    register_global_form();
    register_acti_form();
    register_ammo_form();
    register_ammo_effect_form();
    register_book_form();
    register_cell_form();
    register_clot_form();
    register_cont_form();
    register_door_form();
    register_key_form();
    register_ligh_form();
    register_misc_form();
    register_eyes_form();
    register_flor_form();
    register_flst_form();
    register_mstt_form();
    register_grass_form();
    register_refr_form();
    register_term_form();
    register_tree_form();
    register_furniture_form();
    register_menu_icon_form();
    register_voice_type_form();
    register_class_form();
}
