# Formats the whole repository with the tools/mano_format executable.
#
# Usage: cmake -P scripts/Format.cmake

# Script-mode arguments arrive starting at CMAKE_ARGV3; this entry point takes
# none, including a bare "--" separator.
if(CMAKE_ARGC GREATER 3)
    message(
        FATAL_ERROR
            "error: unrecognized argument: ${CMAKE_ARGV3}\nUsage: cmake -P scripts/Format.cmake"
    )
endif()

set(MANO_BUILD_DIR "${CMAKE_CURRENT_LIST_DIR}/../build/tools")
set(MANO_TOOLS_DIR "${CMAKE_CURRENT_LIST_DIR}/../tools")

find_program(MANO_NINJA_PROGRAM ninja)
set(MANO_FORMAT_GENERATOR "")

if(MANO_NINJA_PROGRAM)
    set(MANO_FORMAT_GENERATOR "Ninja")
endif()

if(EXISTS "${MANO_BUILD_DIR}/CMakeCache.txt")
    # Already configured: build incrementally with the cached generator.
    execute_process(
        COMMAND "${CMAKE_COMMAND}" --build "${MANO_BUILD_DIR}" --config Release
                --target mano_format RESULT_VARIABLE MANO_BUILD_RESULT)
else()
    set(MANO_CONFIGURE_ARGS -S "${MANO_TOOLS_DIR}" -B "${MANO_BUILD_DIR}"
                            -DCMAKE_BUILD_TYPE=Release)

    if(MANO_FORMAT_GENERATOR)
        list(APPEND MANO_CONFIGURE_ARGS -G "${MANO_FORMAT_GENERATOR}")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" ${MANO_CONFIGURE_ARGS}
                    RESULT_VARIABLE MANO_CONFIGURE_RESULT)

    if(NOT MANO_CONFIGURE_RESULT EQUAL 0)
        message(
            FATAL_ERROR "Configuring tools failed: ${MANO_CONFIGURE_RESULT}")
    endif()
    execute_process(
        COMMAND "${CMAKE_COMMAND}" --build "${MANO_BUILD_DIR}" --config Release
                --target mano_format RESULT_VARIABLE MANO_BUILD_RESULT)
endif()

if(NOT MANO_BUILD_RESULT EQUAL 0)
    message(FATAL_ERROR "Building mano_format failed: ${MANO_BUILD_RESULT}")
endif()

set(MANO_EXE_SUFFIX "")

if(WIN32)
    set(MANO_EXE_SUFFIX ".exe")

    # Ninja (single-config) puts the executable next to the cache; multi-config
    # generators put it under Release/.
    if(EXISTS "${MANO_BUILD_DIR}/mano_format.exe")
        set(MANO_FORMAT_EXE "${MANO_BUILD_DIR}/mano_format.exe")
    else()
        set(MANO_FORMAT_EXE "${MANO_BUILD_DIR}/Release/mano_format.exe")
    endif()
else()
    set(MANO_FORMAT_EXE "${MANO_BUILD_DIR}/mano_format")
endif()

if(NOT EXISTS "${MANO_FORMAT_EXE}")
    message(FATAL_ERROR "mano_format not found at ${MANO_FORMAT_EXE}")
endif()

execute_process(
    COMMAND "${MANO_FORMAT_EXE}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
    RESULT_VARIABLE MANO_FORMAT_RESULT)

if(NOT MANO_FORMAT_RESULT EQUAL 0)
    message(FATAL_ERROR "Formatting failed: ${MANO_FORMAT_RESULT}")
endif()
