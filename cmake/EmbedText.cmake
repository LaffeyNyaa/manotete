if(CMAKE_ARGC LESS 7)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedText.cmake <output.h> <output.c|-> <prefix> <source>..."
    )
endif()

include("${CMAKE_CURRENT_LIST_DIR}/EmbedCommon.cmake")

# A `-` source path keeps the strings in the header with internal linkage.
set(output_header "${CMAKE_ARGV3}")
set(output_source "${CMAKE_ARGV4}")
set(symbol_prefix "${CMAKE_ARGV5}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

if(output_source STREQUAL "-")
    set(external_linkage FALSE)
else()
    set(external_linkage TRUE)
endif()

mano_embed_guard("${output_header}" guard_macro)

set(content
    "#ifndef ${guard_macro}\n#define ${guard_macro}\n\n#include <stddef.h>\n\ntypedef struct mano_engine_shaders_text {\n    const char *data;\n    size_t size;\n} mano_engine_shaders_text_t;\n\n"
)

get_filename_component(header_name "${output_header}" NAME)

set(definitions "#include \"${header_name}\"\n\n#include <stddef.h>\n\n")

set(block_separator "")

foreach(argument_index RANGE 6 ${last_argument_index})
    set(source_file "${CMAKE_ARGV${argument_index}}")
    get_filename_component(source_name "${source_file}" NAME)
    string(REPLACE "." "_" symbol_stem "${source_name}")
    set(symbol_name "${symbol_prefix}_${symbol_stem}")

    mano_embed_text_bytes("${source_file}" source_bytes)

    if(external_linkage)
        string(
            APPEND
            content
            "${block_separator}\nextern const mano_engine_shaders_text_t ${symbol_name};"
        )

        string(
            APPEND
            definitions
            "${block_separator}\nstatic const char ${symbol_name}_data[] = {\n${source_bytes}};\nconst mano_engine_shaders_text_t ${symbol_name} = {${symbol_name}_data, sizeof(${symbol_name}_data) - 1U};"
        )
    else()
        string(
            APPEND
            content
            "${block_separator}\nstatic const char ${symbol_name}_data[] = {\n${source_bytes}};\nstatic const mano_engine_shaders_text_t ${symbol_name} = {${symbol_name}_data, sizeof(${symbol_name}_data) - 1U};"
        )
    endif()
    set(block_separator "\n")
endforeach()

string(APPEND content "\n\n#endif // ${guard_macro}\n")

mano_embed_write("${output_header}" "${content}")

if(external_linkage)
    mano_embed_write("${output_source}" "${definitions}")
endif()
