#include "tes_object_stat.hpp"
#include "tes_acoustic_space.hpp"
#include "tes_actor_value.hpp"
#include "tes_climate.hpp"
#include "tes_combat_style.hpp"
#include "tes_constructible.hpp"
#include "tes_default_objects.hpp"
#include "tes_effect_shader.hpp"
#include "tes_effect_setting.hpp"
#include "tes_enchantment.hpp"
#include "tes_hair.hpp"
#include "tes_idle_marker.hpp"
#include "tes_image_space.hpp"
#include "tes_impact_data.hpp"
#include "tes_impact_data_set.hpp"
#include "tes_land_texture.hpp"
#include "tes_lev_creature.hpp"
#include "tes_load_screen_type.hpp"
#include "tes_lev_spell.hpp"
#include "tes_media_set.hpp"
#include "tes_message.hpp"
#include "tes_music_type.hpp"
#include "tes_note.hpp"
#include "tes_object_alch.hpp"
#include "tes_object_arma.hpp"
#include "tes_object_armo.hpp"
#include "tes_object_bptd.hpp"
#include "tes_object_creature.hpp"
#include "tes_object_expl.hpp"
#include "tes_object_hdpt.hpp"
#include "tes_object_imad.hpp"
#include "tes_object_imod.hpp"
#include "tes_object_ingr.hpp"
#include "tes_object_lgtm.hpp"
#include "tes_object_lvli.hpp"
#include "tes_object_lvln.hpp"
#include "tes_object_npc.hpp"
#include "tes_object_proj.hpp"
#include "tes_object_scol.hpp"
#include "tes_object_weap.hpp"
#include "tes_package.hpp"
#include "tes_perk.hpp"
#include "tes_quest.hpp"
#include "tes_race.hpp"
#include "tes_ragdoll.hpp"
#include "tes_recipe.hpp"
#include "tes_recipe_category.hpp"
#include "tes_reputation.hpp"
#include "tes_region.hpp"
#include "tes_script_form.hpp"
#include "tes_skill.hpp"
#include "tes_sound.hpp"
#include "tes_spell_item.hpp"
#include "tes_texture_set.hpp"
#include "tes_talking_activator.hpp"
#include "tes_topic.hpp"
#include "tes_water_form.hpp"
#include "tes_weather.hpp"
#include "tes_world_space.hpp"
#include "tes_object_acti.hpp"
#include "tes_object_addn.hpp"
#include "tes_object_anio.hpp"
#include "tes_object_ammo.hpp"
#include "tes_object_ammo_effect.hpp"
#include "tes_object_book.hpp"
#include "tes_object_cell.hpp"
#include "tes_object_cont.hpp"
#include "tes_object_eczn.hpp"
#include "tes_object_idle.hpp"
#include "tes_object_land.hpp"
#include "tes_object_pwat.hpp"
#include "tes_object_clot.hpp"
#include "tes_object_flor.hpp"
#include "tes_object_flst.hpp"
#include "tes_object_mstt.hpp"
#include "tes_object_refr.hpp"
#include "tes_object_term.hpp"
#include "tes_load_screen.hpp"
#include "tes_grass.hpp"
#include "tes_health_stage.hpp"
#include "tes_object_tree.hpp"
#include "tes_object_door.hpp"
#include "tes_global.hpp"
#include "tes_camera_path.hpp"
#include "tes_camera_shot.hpp"
#include "tes_caravan_deck.hpp"
#include "tes_debris.hpp"
#include "tes_eyes.hpp"
#include "tes_faction.hpp"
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
    register_addn_form();
    register_eczn_form();
    register_idle_form();
    register_land_form();
    register_pwat_form();
    register_anio_form();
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
    register_camera_path_form();
    register_camera_shot_form();
    register_debris_form();
    register_eyes_form();
    register_faction_form();
    register_flor_form();
    register_flst_form();
    register_mstt_form();
    register_grass_form();
    register_refr_form();
    register_load_screen_form();
    register_term_form();
    register_tree_form();
    register_furniture_form();
    register_menu_icon_form();
    register_voice_type_form();
    register_class_form();
    register_acoustic_space_form();
    register_actor_value_form();
    register_alch_form();
    register_arma_form();
    register_armo_form();
    register_bptd_form();
    register_climate_form();
    register_combat_style_form();
    register_constructible_form();
    register_creature_form();
    register_default_objects_form();
    register_effect_shader_form();
    register_effect_form();
    register_enchantment_form();
    register_expl_form();
    register_hair_form();
    register_idle_marker_form();
    register_hdpt_form();
    register_imad_form();
    register_image_space_form();
    register_imod_form();
    register_impact_form();
    register_impact_set_form();
    register_ingr_form();
    register_lgtm_form();
    register_lvli_form();
    register_lvln_form();
    register_land_texture_form();
    register_load_screen_type_form();
    register_lvlc_form();
    register_lvsp_form();
    register_media_set_form();
    register_message_form();
    register_music_type_form();
    register_note_form();
    register_npc_form();
    register_package_form();
    register_perk_form();
    register_quest_form();
    register_ragdoll_form();
    register_race_form();
    register_recipe_form();
    register_recipe_category_form();
    register_reputation_form();
    register_proj_form();
    register_region_form();
    register_scol_form();
    register_script_form();
    register_skill_form();
    register_sound_form();
    register_spell_form();
    register_texture_set_form();
    register_talking_activator_form();
    register_topic_form();
    register_water_form();
    register_weap_form();
    register_weather_form();
    register_world_space_form();
    register_caravan_deck_form();
    register_health_stage_forms();
}
