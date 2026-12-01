if(CMAKE_ARGC LESS 5)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/ManoEmbedText.cmake <output.h> <source>...")
endif()

set(output_header "${CMAKE_ARGV3}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

set(content "#pragma once\n\nnamespace mano::engine::shaders {\n")
set(block_separator "")

foreach(argument_index RANGE 4 ${last_argument_index})
    set(source_file "${CMAKE_ARGV${argument_index}}")

    get_filename_component(source_name "${source_file}" NAME)
    string(REPLACE "." "_" symbol_name "${source_name}")

    file(READ "${source_file}" source_text)
    string(REPLACE "\r\n" "\n" source_text "${source_text}")
    string(REPLACE "\\" "\\\\" source_text "${source_text}")
    string(REPLACE "\"" "\\\"" source_text "${source_text}")
    string(REPLACE "\n" "\\n\"\n    \"" source_text "${source_text}")

    string(
        APPEND
        content
        "${block_separator}\ninline constexpr const char ${symbol_name}[] =\n    \"${source_text}\";"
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
