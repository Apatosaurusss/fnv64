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

add_executable(fnv64_x64 src/main.cpp src/bsa_header.cpp src/bsa_archive.cpp
    src/plugin_header.cpp src/save_index.cpp src/virtual_pages.cpp src/nif_index.cpp
    src/zlib_decode.cpp)
target_link_libraries(fnv64_x64 PRIVATE fnv_zlib dbghelp)
target_compile_features(fnv64_x64 PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(fnv64_x64 PRIVATE /W4 /permissive- /we4302 /we4311 /we4312)
else()
    target_compile_options(fnv64_x64 PRIVATE -Wall -Wextra -Wpedantic)
endif()

