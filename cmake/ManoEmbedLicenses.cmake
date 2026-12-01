if(CMAKE_ARGC LESS 4)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/ManoEmbedLicenses.cmake <output.h> <source>..."
    )
endif()

# The About screen shows the exact texts that ship in dist, so the strings are
# compiled in instead of being read from a path that differs per platform. Every
# source file is one document the page shows verbatim — a component's complete
# upstream license text stored under its component name (licenses/sdl.txt,
# licenses/freetype.txt, ...) or, for the written offer, the repository's
# SOURCE-OFFER.md; the array is keyed by that file name, and the About table is
# the one place that maps a document to its file, so adding one means adding its
# file and its row and nothing else.
set(output_header "${CMAKE_ARGV3}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

set(content
    "#pragma once\n\n#include <string_view>\n\nnamespace mano::game::about {\n\nstruct embedded_license {\n    std::string_view file;\n    std::string_view text;\n};\n\ninline constexpr embedded_license embedded_licenses[] = {"
)

set(block_separator "")

foreach(argument_index RANGE 4 ${last_argument_index})
    set(source_file "${CMAKE_ARGV${argument_index}}")
    get_filename_component(source_name "${source_file}" NAME)

    file(READ "${source_file}" source_text)
    string(REPLACE "\r\n" "\n" source_text "${source_text}")
    string(REPLACE "\\" "\\\\" source_text "${source_text}")
    string(REPLACE "\"" "\\\"" source_text "${source_text}")
    string(REPLACE "\n" "\\n\"\n    \"" source_text "${source_text}")

    string(APPEND content
           "${block_separator}\n{\"${source_name}\",\n    \"${source_text}\"},")

    set(block_separator "\n")
endforeach()

string(APPEND content "\n};\n\n} // namespace mano::game::about\n")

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
