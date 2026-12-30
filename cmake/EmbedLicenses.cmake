if(CMAKE_ARGC LESS 6)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedLicenses.cmake <output.h> <output.c> <source>..."
    )
endif()

include("${CMAKE_CURRENT_LIST_DIR}/EmbedPython.cmake")

# The About screen shows the exact texts that ship in dist, so the strings are
# compiled in instead of being read from a path that differs per platform. Each
# source file is one document shown verbatim; the generated table is keyed by
# file name, and the documents share one raw DEFLATE stream.
set(source_files "")

math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

foreach(argument_index RANGE 5 ${last_argument_index})
    list(APPEND source_files "${CMAKE_ARGV${argument_index}}")
endforeach()

mano_run_embed_script(embed_licenses.py "${CMAKE_ARGV3}" "${CMAKE_ARGV4}"
                      ${source_files})
