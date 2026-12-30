if(CMAKE_ARGC LESS 8)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedLocales.cmake <output.h> <output.c> <namespace> <default-code> <source>..."
    )
endif()

include("${CMAKE_CURRENT_LIST_DIR}/EmbedPython.cmake")

# The UI text tables under assets/locales/ are compiled in so no platform has to
# find them at runtime. They ship as one raw DEFLATE blob, and the generator
# keeps enforcing the same key sets, camelCase ids and selector labels.
set(source_files "")

math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

foreach(argument_index RANGE 7 ${last_argument_index})
    list(APPEND source_files "${CMAKE_ARGV${argument_index}}")
endforeach()

mano_run_embed_script(embed_locales.py "${CMAKE_ARGV3}" "${CMAKE_ARGV4}"
                      "${CMAKE_ARGV5}" "${CMAKE_ARGV6}" ${source_files})
