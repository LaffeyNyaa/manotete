if(CMAKE_ARGC LESS 8)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedBinary.cmake <output.h> <output.cpp|-> <namespace> <suffix> <blob>..."
    )
endif()

# A `-` source path keeps the arrays in the header with internal linkage, which
# is what a blob shared by two separate libraries needs: the inference module
# compiles shaders without linking the engine, so an external definition could
# only live in one of them.
set(output_header "${CMAKE_ARGV3}")
set(output_source "${CMAKE_ARGV4}")
set(embed_namespace "${CMAKE_ARGV5}")
set(symbol_suffix "${CMAKE_ARGV6}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

if(output_source STREQUAL "-")
    set(external_linkage FALSE)
else()
    set(external_linkage TRUE)
endif()

# The guard macro mirrors the header's include path: one generated under the
# "generated/manotete/" tree is included by that full path, anything else is
# included by its bare file name.
string(REPLACE "\\" "/" guard_header_path "${output_header}")

if(guard_header_path MATCHES ".*/generated/(manotete/.*)$")
    set(guard_include_path "${CMAKE_MATCH_1}")
else()
    get_filename_component(guard_include_path "${guard_header_path}" NAME)
endif()

string(TOUPPER "${guard_include_path}" guard_macro)
string(REGEX REPLACE "[^A-Z0-9]" "_" guard_macro "${guard_macro}")

set(content
    "#ifndef ${guard_macro}\n#define ${guard_macro}\n\n#include <cstdint>\n\nnamespace ${embed_namespace} {\n"
)

get_filename_component(header_name "${output_header}" NAME)

set(definitions
    "#include \"${header_name}\"\n\n#include <cstdint>\n\nnamespace ${embed_namespace} {\n"
)

set(block_separator "")

foreach(argument_index RANGE 7 ${last_argument_index})
    set(source_file "${CMAKE_ARGV${argument_index}}")

    # Assets such as fonts and audio live in Git LFS.  A checkout without
    # git-lfs installed leaves a ~130 byte pointer record where the file should
    # be, and that text embeds just as happily as the real bytes: the game then
    # ships a broken blob that only fails at run time.  The LFS pointer always
    # opens with its version line, so sniffing the head here turns a silent
    # runtime failure into a build error naming the file.
    file(READ "${source_file}" source_head_hex HEX LIMIT 96)

    if(source_head_hex MATCHES
       "^76657273696f6e2068747470733a2f2f6769742d6c6673")
        message(
            FATAL_ERROR
                "'${source_file}' is a Git LFS pointer, not the asset: install git-lfs and run \`git lfs pull\` before embedding it."
        )
    endif()
    get_filename_component(source_stem "${source_file}" NAME_WE)
    set(symbol_name "${source_stem}${symbol_suffix}")

    file(READ "${source_file}" source_hex HEX)
    string(LENGTH "${source_hex}" hex_length)
    math(EXPR byte_count "${hex_length} / 2")

    set(bytes "    ")
    math(EXPR last_byte_index "${byte_count} - 1")

    foreach(byte_index RANGE 0 ${last_byte_index})
        math(EXPR char_index "${byte_index} * 2")
        string(SUBSTRING "${source_hex}" "${char_index}" 2 byte)
        string(APPEND bytes "0x${byte}")

        if(byte_index LESS last_byte_index)
            math(EXPR column "${byte_index} % 16")

            if(column EQUAL 15)
                string(APPEND bytes ",\n    ")
            else()
                string(APPEND bytes ", ")
            endif()
        endif()
    endforeach()
    if(external_linkage)
        string(
            APPEND
            content
            "${block_separator}\nextern const unsigned char ${symbol_name}[];\nextern const std::uint32_t ${symbol_name}_size;"
        )

        string(
            APPEND
            definitions
            "${block_separator}\nconst unsigned char ${symbol_name}[] = {\n${bytes}};\nconst std::uint32_t ${symbol_name}_size = static_cast<std::uint32_t>(sizeof(${symbol_name}));"
        )
    else()
        string(
            APPEND
            content
            "${block_separator}\nconst unsigned char ${symbol_name}[] = {\n${bytes}};\nconst std::uint32_t ${symbol_name}_size = static_cast<std::uint32_t>(sizeof(${symbol_name}));"
        )
    endif()
    set(block_separator "\n")
endforeach()

string(APPEND content "\n}\n\n#endif // ${guard_macro}\n")
string(APPEND definitions "\n}\n")

get_filename_component(output_directory "${output_header}" DIRECTORY)

if(output_directory)
    file(MAKE_DIRECTORY "${output_directory}")
endif()

# CONFIGURE, not WRITE: file(WRITE) emits CRLF on Windows, and CONFIGURE skips
# rewriting when the content is unchanged.
file(
    CONFIGURE
    OUTPUT
    "${output_header}"
    CONTENT
    "${content}"
    NEWLINE_STYLE
    UNIX)

if(external_linkage)
    get_filename_component(source_directory "${output_source}" DIRECTORY)

    if(source_directory)
        file(MAKE_DIRECTORY "${source_directory}")
    endif()
    file(
        CONFIGURE
        OUTPUT
        "${output_source}"
        CONTENT
        "${definitions}"
        NEWLINE_STYLE
        UNIX)
endif()
