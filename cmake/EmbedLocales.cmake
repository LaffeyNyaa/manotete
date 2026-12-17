if(CMAKE_ARGC LESS 8)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedLocales.cmake <output.h> <output.cpp> <namespace> <default-code> <source>..."
    )
endif()

# The UI text tables under assets/locales/ are compiled in so no platform has to
# find them at runtime. They ship as one raw DEFLATE blob rather than plaintext
# string tables, and the generator keeps enforcing the same key sets, the
# camelCase ids and each language's `languageXxx` selector label at build time.
set(output_header "${CMAKE_ARGV3}")
set(output_source "${CMAKE_ARGV4}")
set(output_namespace "${CMAKE_ARGV5}")
set(default_language "${CMAKE_ARGV6}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

set(source_files "")

foreach(argument_index RANGE 7 ${last_argument_index})
    list(APPEND source_files "${CMAKE_ARGV${argument_index}}")
endforeach()

get_filename_component(module_directory "${CMAKE_CURRENT_LIST_FILE}" DIRECTORY)
include("${module_directory}/EmbedPython.cmake")
manotete_find_embed_python(python_executable)

execute_process(
    COMMAND
        "${python_executable}"
        "${module_directory}/../scripts/embed/embed_locales.py"
        "${output_header}" "${output_source}" "${output_namespace}"
        "${default_language}" ${source_files}
    RESULT_VARIABLE embed_result)

if(NOT embed_result EQUAL 0)
    message(
        FATAL_ERROR "EmbedLocales: embed_locales.py failed (${embed_result})")
endif()
