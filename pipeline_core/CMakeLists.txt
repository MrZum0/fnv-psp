cmake_minimum_required(VERSION 3.16)
project(fnv-pipeline C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

add_executable(fnv-pipeline
    pipeline_main.c
    bsa_tool.c
    tex_tool.c
    nif_tool.c
    esm_tool.c
    profile_tool.c
)

target_include_directories(fnv-pipeline PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../common
)

target_link_libraries(fnv-pipeline PRIVATE ZLIB::ZLIB Threads::Threads)

if(NOT WIN32)
    target_link_libraries(fnv-pipeline PRIVATE m)
endif()

if(MSVC)
    target_compile_definitions(fnv-pipeline PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(fnv-pipeline PRIVATE /W3 /O2)
else()
    target_compile_options(fnv-pipeline PRIVATE -O2 -Wall -Wextra)
endif()
