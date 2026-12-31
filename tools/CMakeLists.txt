cmake_minimum_required(VERSION 3.28)

project(mano_tools LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(MANO_TOOLS_SOURCES
    src/main.c
    src/run.c
    src/pool.c
    src/outcome.c
    src/targets.c
    src/blank.c
    src/blank_c.c
    src/blank_cmake.c
    src/json.c
    src/process.c
    src/text.c)

add_executable(mano_format ${MANO_TOOLS_SOURCES})

target_include_directories(mano_format
                           PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

# The two embedders share everything except their entry point.
set(MANO_EMBED_SOURCES src/embed/common.c src/embed/deflate.c src/embed/json.c
                       src/embed/locales.c src/embed/licenses.c)

add_executable(mano_embed_locales ${MANO_EMBED_SOURCES}
                                  src/embed/main_locales.c)

add_executable(mano_embed_licenses ${MANO_EMBED_SOURCES}
                                   src/embed/main_licenses.c)

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    set(MANO_WARNING_FLAGS /W4 /permissive- /utf-8)
else()
    set(MANO_WARNING_FLAGS -Wall -Wextra -Wpedantic)
endif()

foreach(target mano_format mano_embed_locales mano_embed_licenses)
    target_include_directories(${target}
                               PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(${target} PRIVATE ${MANO_WARNING_FLAGS})
endforeach()
