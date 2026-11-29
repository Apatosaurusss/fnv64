cmake_minimum_required(VERSION 3.24)

project(nv64_engine LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "nv64_engine requires a 64-bit toolchain")
endif()

add_executable(nv64_engine
    src/bsa_header.cpp
    src/data_inventory.cpp
    src/main.cpp
)

target_include_directories(nv64_engine PRIVATE include)
target_compile_features(nv64_engine PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(nv64_engine PRIVATE /W4 /permissive-)
else()
    target_compile_options(nv64_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
