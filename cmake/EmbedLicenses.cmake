if(CMAKE_ARGC LESS 5)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedLicenses.cmake <output.h> <output.cpp> <source>..."
    )
endif()

# The About screen shows the exact texts that ship in dist, so the strings are
# compiled in instead of being read from a path that differs per platform. Every
# source file is one document the page shows verbatim — a component's complete
# upstream license text stored under its component name (licenses/sdl.txt,
# licenses/freetype.txt, ...) or, for the written offer, the repository's
# SOURCE_OFFER.md; the array is keyed by that file name, and the About table is
# the one place that maps a document to its file, so adding one means adding its
# file and its row and nothing else. The documents share one raw DEFLATE stream
# so the binary carries their compressed bytes rather than ~300 KB of plaintext.
set(output_header "${CMAKE_ARGV3}")
set(output_source "${CMAKE_ARGV4}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

set(source_files "")

foreach(argument_index RANGE 5 ${last_argument_index})
    list(APPEND source_files "${CMAKE_ARGV${argument_index}}")
endforeach()

get_filename_component(module_directory "${CMAKE_CURRENT_LIST_FILE}" DIRECTORY)
include("${module_directory}/EmbedPython.cmake")
manotete_find_embed_python(python_executable)

execute_process(
    COMMAND
        "${python_executable}"
        "${module_directory}/../scripts/embed/embed_licenses.py"
        "${output_header}" "${output_source}" ${source_files}
    RESULT_VARIABLE embed_result)

if(NOT embed_result EQUAL 0)
    message(
        FATAL_ERROR "EmbedLicenses: embed_licenses.py failed (${embed_result})")
endif()
