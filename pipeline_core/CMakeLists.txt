cmake_minimum_required(VERSION 3.16)
project(fnv-pipeline C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

add_executable(fnv-pipeline
    pipeline_cli.c
    bsa_reader.c
    esm_parser.c
    nif_compiler.c
    kf_compiler.c
    tex_compiler.c
    pack_writer.c
    audio_video_stage.c
    self_test_fixture.c
)

target_include_directories(fnv-pipeline PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../fnv_decomp_bridge
)

target_link_libraries(fnv-pipeline PRIVATE ZLIB::ZLIB Threads::Threads)

if(NOT WIN32)
    target_link_libraries(fnv-pipeline PRIVATE m)
endif()

if(MSVC)
    target_compile_definitions(fnv-pipeline PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(fnv-pipeline PRIVATE /W3 /O2)
else()
    target_compile_options(fnv-pipeline PRIVATE -O2 -Wall -Wextra -Werror)
endif()
