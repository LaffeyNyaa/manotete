# The two embedders share everything except their entry point.
set(MANO_EMBED_SOURCES src/common.c src/deflate.c src/json.c src/locales.c
                       src/licenses.c)

add_executable(mano_embed_locales ${MANO_EMBED_SOURCES} src/main_locales.c)

add_executable(mano_embed_licenses ${MANO_EMBED_SOURCES} src/main_licenses.c)

foreach(target mano_embed_locales mano_embed_licenses)
    target_include_directories(${target}
                               PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
endforeach()
