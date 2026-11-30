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
    src/form_arena.cpp src/form_registry.cpp src/form_factory.cpp src/form_load_order.cpp src/tes_object_stat.cpp src/tes_object_acti.cpp src/tes_object_cell.cpp src/tes_object_clot.cpp src/tes_object_ammo.cpp src/tes_object_ammo_effect.cpp src/tes_object_book.cpp src/tes_object_cont.cpp src/tes_object_door.cpp src/tes_object_flor.cpp src/tes_object_key.cpp src/tes_object_ligh.cpp src/tes_object_flst.cpp src/tes_object_misc.cpp src/tes_object_mstt.cpp src/tes_object_refr.cpp src/tes_object_term.cpp src/tes_object_tree.cpp src/tes_global.cpp src/tes_eyes.cpp src/tes_furniture.cpp src/tes_menu_icon.cpp src/tes_voice_type.cpp src/tes_class.cpp src/tes_object_weap_data.cpp src/tes_grass.cpp
    src/recursive_spin_lock.cpp)
target_include_directories(fnv64_core PUBLIC src)
target_link_libraries(fnv64_core PUBLIC fnv_zlib)
target_compile_features(fnv64_core PRIVATE cxx_std_17)
fnv64_warnings(fnv64_core)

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
        tests/test_load_order.cpp tests/test_fixed_pool.cpp tests/test_heap_arena.cpp tests/test_tes_eyes.cpp tests/test_tes_furniture.cpp tests/test_tes_menu_icon.cpp tests/test_tes_voice_type.cpp tests/test_tes_class.cpp
        tests/test_form_registry.cpp tests/test_form_factory.cpp tests/test_tes_object_stat.cpp tests/test_tes_object_acti.cpp tests/test_tes_object_cell.cpp tests/test_tes_object_clot.cpp tests/test_tes_object_ammo.cpp tests/test_tes_object_ammo_effect.cpp tests/test_tes_object_book.cpp tests/test_tes_object_cont.cpp tests/test_tes_object_door.cpp tests/test_tes_object_flor.cpp tests/test_tes_object_key.cpp tests/test_tes_object_ligh.cpp tests/test_tes_object_flst.cpp tests/test_tes_object_misc.cpp tests/test_tes_object_mstt.cpp tests/test_tes_object_refr.cpp tests/test_tes_object_term.cpp tests/test_tes_object_tree.cpp tests/test_tes_global.cpp tests/test_tes_object_weap_data.cpp tests/test_tes_grass.cpp
        tests/test_form_load.cpp tests/test_form_load_order.cpp)
    target_include_directories(fnv64_x64_tests PRIVATE tests)
    target_link_libraries(fnv64_x64_tests PRIVATE fnv64_core)
    target_compile_features(fnv64_x64_tests PRIVATE cxx_std_17)
    fnv64_warnings(fnv64_x64_tests)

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
