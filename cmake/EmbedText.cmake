if(CMAKE_ARGC LESS 6)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedText.cmake <output.h> <output.cpp|-> <source>..."
    )
endif()

# A `-` source path keeps the strings in the header with internal linkage, which
# is what the shader sources need: the inference module compiles them without
# linking the engine, so an external definition could only live in one of them.
set(output_header "${CMAKE_ARGV3}")
set(output_source "${CMAKE_ARGV4}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

if(output_source STREQUAL "-")
    set(external_linkage FALSE)
else()
    set(external_linkage TRUE)
endif()

# The guard macro follows the EmbedBinary rule: derive it from the header's path
# under the generated root, so a same-named header in another generated
# directory cannot claim this guard.
string(REPLACE "\\" "/" guard_header_path "${output_header}")

if(guard_header_path MATCHES ".*/generated/(.*)$")
    set(guard_include_path "${CMAKE_MATCH_1}")
else()
    get_filename_component(guard_include_path "${guard_header_path}" NAME)
endif()

string(TOUPPER "${guard_include_path}" guard_macro)
string(REGEX REPLACE "[^A-Z0-9]" "_" guard_macro "${guard_macro}")

set(content
    "#ifndef ${guard_macro}\n#define ${guard_macro}\n\n#include <string_view>\n\nnamespace manotete::engine::shaders {\n"
)

get_filename_component(header_name "${output_header}" NAME)

set(definitions
    "#include \"${header_name}\"\n\n#include <string_view>\n\nnamespace manotete::engine::shaders {\n"
)

set(block_separator "")

foreach(argument_index RANGE 5 ${last_argument_index})
    set(source_file "${CMAKE_ARGV${argument_index}}")

    get_filename_component(source_name "${source_file}" NAME)
    string(REPLACE "." "_" symbol_name "${source_name}")

    file(READ "${source_file}" source_text)
    string(REPLACE "\r\n" "\n" source_text "${source_text}")
    string(REPLACE "\\" "\\\\" source_text "${source_text}")
    string(REPLACE "\"" "\\\"" source_text "${source_text}")
    string(REPLACE "\n" "\\n\"\n    \"" source_text "${source_text}")

    if(external_linkage)
        string(
            APPEND content
            "${block_separator}\nextern const std::string_view ${symbol_name};")

        string(
            APPEND
            definitions
            "${block_separator}\nconstexpr std::string_view ${symbol_name} =\n    \"${source_text}\";"
        )
    else()
        string(
            APPEND
            content
            "${block_separator}\nconstexpr std::string_view ${symbol_name} =\n    \"${source_text}\";"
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
