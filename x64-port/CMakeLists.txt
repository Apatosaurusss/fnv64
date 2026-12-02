cmake_minimum_required(VERSION 3.20)

project(fnv64_x64 LANGUAGES C CXX)

set(ZLIB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/zlib-1.2.1" CACHE PATH "Local zlib source")
add_library(fnv_zlib STATIC
    ${ZLIB_ROOT}/adler32.c ${ZLIB_ROOT}/compress.c ${ZLIB_ROOT}/crc32.c
    ${ZLIB_ROOT}/deflate.c ${ZLIB_ROOT}/infback.c ${ZLIB_ROOT}/inffast.c
    ${ZLIB_ROOT}/inflate.c ${ZLIB_ROOT}/inftrees.c ${ZLIB_ROOT}/trees.c
    ${ZLIB_ROOT}/uncompr.c ${ZLIB_ROOT}/zutil.c)
target_include_directories(fnv_zlib PUBLIC ${ZLIB_ROOT})

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "This prototype must be configured with a 64-bit toolchain.")
endif()

function(fnv64_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /we4302 /we4311 /we4312)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# The readers and allocator live in a library so the command-line target and the tests build them once.
add_library(fnv64_core STATIC
    src/bsa_header.cpp src/bsa_archive.cpp src/plugin_header.cpp
    src/save_index.cpp src/virtual_pages.cpp src/nif_index.cpp src/zlib_decode.cpp
    src/form_store.cpp src/path_util.cpp src/collision.cpp src/bsa_hash.cpp src/bs_random.cpp src/vfs.cpp
    src/load_order.cpp src/fixed_pool.cpp src/heap_arena.cpp
    src/form_arena.cpp src/form_registry.cpp src/form_factory.cpp src/form_load_order.cpp src/tes_object_stat.cpp src/tes_object_acti.cpp src/tes_object_addn.cpp src/tes_object_anio.cpp src/tes_object_cell.cpp src/tes_object_clot.cpp src/tes_object_eczn.cpp src/tes_object_ammo.cpp src/tes_object_ammo_effect.cpp src/tes_object_book.cpp src/tes_object_cont.cpp src/tes_object_door.cpp src/tes_object_flor.cpp src/tes_object_idle.cpp src/tes_object_key.cpp src/tes_object_land.cpp src/tes_object_pwat.cpp src/tes_object_ligh.cpp src/tes_object_flst.cpp src/tes_object_misc.cpp src/tes_object_mstt.cpp src/tes_object_refr.cpp src/tes_object_term.cpp src/tes_object_tree.cpp src/tes_global.cpp src/tes_eyes.cpp src/tes_faction.cpp src/tes_furniture.cpp src/tes_menu_icon.cpp src/tes_voice_type.cpp src/tes_class.cpp src/tes_object_weap_data.cpp src/tes_grass.cpp src/tes_load_screen.cpp
    src/recursive_spin_lock.cpp)
target_include_directories(fnv64_core PUBLIC src)
target_link_libraries(fnv64_core PUBLIC fnv_zlib)
target_compile_features(fnv64_core PRIVATE cxx_std_17)
fnv64_warnings(fnv64_core)

# The ported record readers, kept out of the main list so it stays readable.
target_sources(fnv64_core PRIVATE
    src/save_change_writer.cpp
    src/tes_acoustic_space.cpp
    src/tes_actor_value.cpp
    src/tes_caravan_deck.cpp
    src/tes_climate.cpp
    src/tes_debris.cpp
    src/tes_combat_style.cpp
    src/tes_constructible.cpp
    src/tes_default_objects.cpp
    src/tes_effect_shader.cpp
    src/tes_effect_setting.cpp
    src/tes_enchantment.cpp
    src/tes_hair.cpp
    src/tes_health_stage.cpp
    src/tes_idle_marker.cpp
    src/tes_image_space.cpp
    src/tes_impact_data.cpp
    src/tes_impact_data_set.cpp
    src/tes_media_set.cpp
    src/tes_message.cpp
    src/tes_music_type.cpp
    src/tes_note.cpp
    src/tes_object_alch.cpp
    src/tes_object_arma.cpp
    src/tes_object_armo.cpp
    src/tes_object_bptd.cpp
    src/tes_object_creature.cpp
    src/tes_object_expl.cpp
    src/tes_object_hdpt.cpp
    src/tes_object_imad.cpp
    src/tes_object_imod.cpp
    src/tes_object_ingr.cpp
    src/tes_object_lgtm.cpp
    src/tes_object_lvli.cpp
    src/tes_land_texture.cpp
    src/tes_lev_creature.cpp
    src/tes_load_screen_type.cpp
    src/tes_lev_spell.cpp
    src/tes_object_lvln.cpp
    src/tes_object_npc.cpp
    src/tes_camera_path.cpp
    src/tes_camera_shot.cpp
    src/tes_object_proj.cpp
    src/tes_object_scol.cpp
    src/tes_object_weap.cpp
    src/tes_package.cpp
    src/tes_perk.cpp
    src/tes_quest.cpp
    src/tes_race.cpp
    src/tes_ragdoll.cpp
    src/tes_recipe.cpp
    src/tes_recipe_category.cpp
    src/tes_region.cpp
    src/tes_reputation.cpp
    src/tes_script_form.cpp
    src/tes_skill.cpp
    src/tes_sound.cpp
    src/tes_spell_item.cpp
    src/tes_texture_set.cpp
    src/tes_talking_activator.cpp
    src/tes_topic.cpp
    src/tes_water_form.cpp
    src/tes_weather.cpp
    src/tes_world_space.cpp)

add_executable(fnv64_x64 src/main.cpp)
target_link_libraries(fnv64_x64 PRIVATE fnv64_core dbghelp)
target_compile_features(fnv64_x64 PRIVATE cxx_std_17)
fnv64_warnings(fnv64_x64)

option(FNV64_BUILD_TESTS "Build the tests for the x64 target" ON)
if(FNV64_BUILD_TESTS)
    enable_testing()
    add_executable(fnv64_x64_tests
        tests/test_main.cpp tests/test_bsa_header.cpp tests/test_bsa_archive.cpp tests/test_plugin_subrecords.cpp
        tests/test_save_header.cpp tests/test_zlib.cpp tests/test_virtual_pages.cpp tests/test_nif_transform.cpp
        tests/test_form_store.cpp tests/test_path_util.cpp tests/test_point3.cpp tests/test_collision.cpp
        tests/test_bsa_hash.cpp tests/test_recursive_spin_lock.cpp tests/test_ni_ref_object.cpp
        tests/test_form_type.cpp tests/test_form_flags.cpp tests/test_save_form_type.cpp
        tests/test_script_commands.cpp tests/test_script_tables.cpp tests/test_vfs.cpp
        tests/test_load_order.cpp tests/test_fixed_pool.cpp tests/test_heap_arena.cpp tests/test_tes_eyes.cpp tests/test_tes_faction.cpp tests/test_tes_furniture.cpp tests/test_tes_menu_icon.cpp tests/test_tes_voice_type.cpp tests/test_tes_class.cpp
        tests/test_form_registry.cpp tests/test_form_factory.cpp tests/test_tes_object_stat.cpp tests/test_tes_object_acti.cpp tests/test_tes_object_addn.cpp tests/test_tes_object_anio.cpp tests/test_tes_object_cell.cpp tests/test_tes_object_clot.cpp tests/test_tes_object_eczn.cpp tests/test_tes_object_ammo.cpp tests/test_tes_object_ammo_effect.cpp tests/test_tes_object_book.cpp tests/test_tes_object_cont.cpp tests/test_tes_object_door.cpp tests/test_tes_object_flor.cpp tests/test_tes_object_idle.cpp tests/test_tes_object_key.cpp tests/test_tes_object_land.cpp tests/test_tes_object_pwat.cpp tests/test_tes_object_ligh.cpp tests/test_tes_object_flst.cpp tests/test_tes_object_misc.cpp tests/test_tes_object_mstt.cpp tests/test_tes_object_refr.cpp tests/test_tes_object_term.cpp tests/test_tes_object_tree.cpp tests/test_tes_global.cpp tests/test_tes_object_weap_data.cpp tests/test_tes_grass.cpp tests/test_tes_load_screen.cpp
        tests/test_form_load.cpp tests/test_form_load_order.cpp)
    target_include_directories(fnv64_x64_tests PRIVATE tests)
    target_link_libraries(fnv64_x64_tests PRIVATE fnv64_core)
    target_compile_features(fnv64_x64_tests PRIVATE cxx_std_17)
    fnv64_warnings(fnv64_x64_tests)

    # Tests for the ported record readers.
    target_sources(fnv64_x64_tests PRIVATE
        tests/test_region.cpp
        tests/test_save_change_writer.cpp
        tests/test_acoustic_space.cpp
        tests/test_tes_actor_value.cpp
        tests/test_tes_caravan_deck.cpp
        tests/test_debris.cpp
        tests/test_tes_climate.cpp
        tests/test_tes_combat_style.cpp
        tests/test_tes_constructible.cpp
        tests/test_default_objects.cpp
        tests/test_effect_shader.cpp
        tests/test_tes_effect_setting.cpp
        tests/test_tes_enchantment.cpp
        tests/test_idle_marker.cpp
        tests/test_tes_hair.cpp
        tests/test_health_stage.cpp
        tests/test_tes_image_space.cpp
        tests/test_tes_impact_data.cpp
        tests/test_tes_impact_data_set.cpp
        tests/test_tes_media_set.cpp
        tests/test_tes_message.cpp
        tests/test_tes_music_type.cpp
        tests/test_tes_note.cpp
        tests/test_tes_object_alch.cpp
        tests/test_tes_object_arma.cpp
        tests/test_tes_object_armo.cpp
        tests/test_tes_object_bptd.cpp
        tests/test_tes_object_creature.cpp
        tests/test_tes_object_expl.cpp
        tests/test_tes_object_hdpt.cpp
        tests/test_tes_object_imad.cpp
        tests/test_tes_object_imod.cpp
        tests/test_tes_object_ingr.cpp
        tests/test_tes_object_lgtm.cpp
        tests/test_tes_object_lvli.cpp
        tests/test_tes_land_texture.cpp
        tests/test_tes_lev_creature.cpp
        tests/test_tes_load_screen_type.cpp
        tests/test_tes_lev_spell.cpp
        tests/test_tes_object_lvln.cpp
        tests/test_tes_object_npc.cpp
        tests/test_tes_camera_path.cpp
        tests/test_tes_camera_shot.cpp
        tests/test_tes_object_proj.cpp
        tests/test_tes_object_scol.cpp
        tests/test_tes_object_weap.cpp
        tests/test_tes_package.cpp
        tests/test_tes_perk.cpp
        tests/test_tes_quest.cpp
        tests/test_tes_race.cpp
        tests/test_tes_ragdoll.cpp
        tests/test_tes_recipe.cpp
        tests/test_tes_recipe_category.cpp
        tests/test_tes_reputation.cpp
        tests/test_tes_script_form.cpp
        tests/test_tes_skill.cpp
        tests/test_tes_sound.cpp
        tests/test_tes_spell_item.cpp
        tests/test_tes_texture_set.cpp
        tests/test_talking_activator.cpp
        tests/test_tes_topic.cpp
        tests/test_tes_water_form.cpp
        tests/test_tes_weather.cpp
        tests/test_tes_world_space.cpp)

    add_test(NAME unit COMMAND fnv64_x64_tests)
    add_test(NAME virtual_pages_cli COMMAND fnv64_x64 --check-virtual-pages)
endif()

# Drivers that run the same inputs through the reference source and the port; see tests/differential/README.md.
option(FNV64_BUILD_DIFFERENTIAL "Build the drivers that compare the port with the reference" OFF)
if(FNV64_BUILD_DIFFERENTIAL)
    add_executable(fnv64_path_port_driver tests/differential/driver_path_port.cpp)
    target_link_libraries(fnv64_path_port_driver PRIVATE fnv64_core)
    target_compile_features(fnv64_path_port_driver PRIVATE cxx_std_17)
    fnv64_warnings(fnv64_path_port_driver)

    add_executable(fnv64_ray_port_driver tests/differential/driver_ray_port.cpp)
    target_link_libraries(fnv64_ray_port_driver PRIVATE fnv64_core)
    target_compile_features(fnv64_ray_port_driver PRIVATE cxx_std_17)
    fnv64_warnings(fnv64_ray_port_driver)

    add_executable(fnv64_scrap_port_driver tests/differential/driver_scrap.cpp)
    target_link_libraries(fnv64_scrap_port_driver PRIVATE fnv64_core)
    target_compile_features(fnv64_scrap_port_driver PRIVATE cxx_std_17)
    fnv64_warnings(fnv64_scrap_port_driver)

    add_executable(fnv64_random_port_driver tests/differential/driver_random.cpp)
    target_link_libraries(fnv64_random_port_driver PRIVATE fnv64_core)
    target_compile_features(fnv64_random_port_driver PRIVATE cxx_std_17)
    fnv64_warnings(fnv64_random_port_driver)
endif()
