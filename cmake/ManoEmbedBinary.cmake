if(CMAKE_ARGC LESS 7)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/ManoEmbedBinary.cmake <output.h> <namespace> <suffix> <blob>..."
    )
endif()

set(output_header "${CMAKE_ARGV3}")
set(embed_namespace "${CMAKE_ARGV4}")
set(symbol_suffix "${CMAKE_ARGV5}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

set(content
    "#pragma once\n\n#include <cstdint>\n\nnamespace ${embed_namespace} {\n")

set(block_separator "")

foreach(argument_index RANGE 6 ${last_argument_index})
    set(source_file "${CMAKE_ARGV${argument_index}}")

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
    string(
        APPEND
        content
        "${block_separator}\ninline constexpr unsigned char ${symbol_name}[] = {\n${bytes}};\ninline constexpr std::uint32_t ${symbol_name}_size = static_cast<std::uint32_t>(sizeof(${symbol_name}));"
    )

    set(block_separator "\n")
endforeach()

string(APPEND content "\n}\n")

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
