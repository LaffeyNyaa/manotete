if(CMAKE_ARGC LESS 8)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedBinary.cmake <output.h> <output.c|-> <prefix> <suffix> <blob>..."
    )
endif()

include("${CMAKE_CURRENT_LIST_DIR}/EmbedCommon.cmake")

# A `-` source path keeps the arrays in the header with internal linkage, which
# is what a blob shared by two separate libraries needs: the inference module
# compiles shaders without linking the engine, so an external definition could
# only live in one of them.
set(output_header "${CMAKE_ARGV3}")
set(output_source "${CMAKE_ARGV4}")
set(symbol_prefix "${CMAKE_ARGV5}")
set(symbol_suffix "${CMAKE_ARGV6}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

if(output_source STREQUAL "-")
    set(external_linkage FALSE)
else()
    set(external_linkage TRUE)
endif()

mano_embed_guard("${output_header}" guard_macro)

set(content
    "#ifndef ${guard_macro}\n#define ${guard_macro}\n\n#include <stdint.h>\n\n")

get_filename_component(header_name "${output_header}" NAME)

set(definitions "#include \"${header_name}\"\n\n#include <stdint.h>\n\n")

set(block_separator "")

foreach(argument_index RANGE 7 ${last_argument_index})
    set(source_file "${CMAKE_ARGV${argument_index}}")

    # Assets such as fonts and audio live in Git LFS. A checkout without git-lfs
    # leaves a ~130 byte pointer record where the file should be, and that text
    # embeds as happily as the real bytes; sniff the head so the build fails
    # here instead of shipping a broken blob that only fails at run time.
    file(READ "${source_file}" source_head_hex HEX LIMIT 96)

    if(source_head_hex MATCHES
       "^76657273696f6e2068747470733a2f2f6769742d6c6673")
        message(
            FATAL_ERROR
                "'${source_file}' is a Git LFS pointer, not the asset: install git-lfs and run `git lfs pull` before embedding it."
        )
    endif()
    get_filename_component(source_stem "${source_file}" NAME_WE)
    set(symbol_name "${symbol_prefix}_${source_stem}${symbol_suffix}")

    mano_embed_hex_bytes("${source_file}" bytes)

    if(external_linkage)
        string(
            APPEND
            content
            "${block_separator}\nextern const unsigned char ${symbol_name}[];\nextern const uint32_t ${symbol_name}_size;"
        )

        string(
            APPEND
            definitions
            "${block_separator}\nconst unsigned char ${symbol_name}[] = {\n${bytes}};\nconst uint32_t ${symbol_name}_size = (uint32_t)sizeof(${symbol_name});"
        )
    else()
        string(
            APPEND
            content
            "${block_separator}\nstatic const unsigned char ${symbol_name}[] = {\n${bytes}};\nstatic const uint32_t ${symbol_name}_size = (uint32_t)sizeof(${symbol_name});"
        )
    endif()
    set(block_separator "\n")
endforeach()

string(APPEND content "\n\n#endif // ${guard_macro}\n")

mano_embed_write("${output_header}" "${content}")

if(external_linkage)
    mano_embed_write("${output_source}" "${definitions}")
endif()
