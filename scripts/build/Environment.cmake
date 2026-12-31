# Environment checks and shared command helpers for the build driver.

function(mano_environment_require_repository_root root)
    foreach(required IN ITEMS "CMakeLists.txt" "vcpkg.json")
        if(NOT EXISTS "${root}/${required}")
            mano_options_error(
                "error: ${required} not found in the current directory.\n       Run this script from the repository root."
            )
        endif()
    endforeach()
endfunction()

function(mano_environment_vcpkg_toolchain_file out)
    set(vcpkg_root "$ENV{VCPKG_ROOT}")

    if(NOT vcpkg_root)
        mano_options_error(
            "error: VCPKG_ROOT environment variable is not set or empty.\n       Set it to your vcpkg installation directory."
        )
    endif()

    cmake_path(CONVERT "${vcpkg_root}" TO_CMAKE_PATH_LIST vcpkg_root NORMALIZE)

    set(${out}
        "${vcpkg_root}/scripts/buildsystems/vcpkg.cmake"
        PARENT_SCOPE)
endfunction()

# Return the vcpkg triplet arguments for the host platform.
function(mano_environment_triplet_arguments out root)
    if(WIN32)
        set(result "-DVCPKG_TARGET_TRIPLET=${MANO_TRIPLET_WINDOWS}")
    else()
        set(result "-DVCPKG_TARGET_TRIPLET=${MANO_TRIPLET_LINUX}"
                   "-DVCPKG_OVERLAY_TRIPLETS=${root}/cmake/triplets")
    endif()

    set(${out}
        "${result}"
        PARENT_SCOPE)
endfunction()

# Print a command and run it in the given working directory.
function(mano_run_command)
    set(arguments "")
    set(cwd "")
    set(mode "command")

    foreach(arg IN LISTS ARGN)
        if(mode STREQUAL "command")
            if(arg STREQUAL "CWD")
                set(mode "cwd")
            else()
                list(APPEND arguments "${arg}")
            endif()
        else()
            set(cwd "${arg}")
        endif()
    endforeach()

    set(quoted "")

    foreach(arg IN LISTS arguments)
        if(arg MATCHES "[ \t]")
            string(APPEND quoted " \"${arg}\"")
        else()
            string(APPEND quoted " ${arg}")
        endif()
    endforeach()

    string(SUBSTRING "${quoted}" 1 -1 quoted)
    message(STATUS "+ ${quoted}")

    execute_process(
        COMMAND ${arguments}
        WORKING_DIRECTORY "${cwd}"
        RESULT_VARIABLE result)

    if(NOT result EQUAL 0)
        set(MANO_LAST_EXIT_CODE
            "${result}"
            PARENT_SCOPE)
    else()
        set(MANO_LAST_EXIT_CODE
            "0"
            PARENT_SCOPE)
    endif()
endfunction()

# Run a command capturing its combined output.
function(mano_capture_command output)
    set(arguments "")
    set(cwd "")
    set(mode "command")

    foreach(arg IN LISTS ARGN)
        if(mode STREQUAL "command")
            if(arg STREQUAL "CWD")
                set(mode "cwd")
            else()
                list(APPEND arguments "${arg}")
            endif()
        else()
            set(cwd "${arg}")
        endif()
    endforeach()

    execute_process(
        COMMAND ${arguments}
        WORKING_DIRECTORY "${cwd}"
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
        RESULT_VARIABLE result)

    set(${output}
        "${out}${err}"
        PARENT_SCOPE)

    set(MANO_LAST_EXIT_CODE
        "${result}"
        PARENT_SCOPE)
endfunction()

# Render an elapsed time in seconds as a short human-readable string.
function(mano_format_duration out seconds)
    math(EXPR minutes "${seconds} / 60")
    math(EXPR remainder "${seconds} - ${minutes} * 60")

    if(minutes EQUAL 0)
        set(text "${remainder}s")
    else()
        set(text "${minutes}m ${remainder}s")
    endif()

    set(${out}
        "${text}"
        PARENT_SCOPE)
endfunction()

# Build the host tools project (format tool and embed tools) once with the host
# compiler in Release configuration; both the native and the Android flow reuse
# the same build/tools directory.
function(mano_environment_host_tools root out_locales out_licenses)
    set(tools_build "${root}/build/tools")

    if(EXISTS "${tools_build}/CMakeCache.txt")
        execute_process(COMMAND "${CMAKE_COMMAND}" --build "${tools_build}"
                                --config Release RESULT_VARIABLE result)
    else()
        find_program(MANO_TOOLS_NINJA ninja)

        set(configure_args -S "${root}/tools" -B "${tools_build}"
                           -DCMAKE_BUILD_TYPE=Release)

        if(MANO_TOOLS_NINJA)
            list(APPEND configure_args -G Ninja)
        endif()
        execute_process(COMMAND "${CMAKE_COMMAND}" ${configure_args}
                        RESULT_VARIABLE result)

        if(NOT result EQUAL 0)
            mano_options_error(
                "error: configuring the host tools failed (exit ${result}).")
        endif()
        execute_process(COMMAND "${CMAKE_COMMAND}" --build "${tools_build}"
                                --config Release RESULT_VARIABLE result)
    endif()

    if(NOT result EQUAL 0)
        mano_options_error(
            "error: building the host tools failed (exit ${result}).")
    endif()

    set(exe_suffix "")

    if(WIN32)
        set(exe_suffix ".exe")

        # Ninja (single-config) puts the executables next to the cache;
        # multi-config generators put them under Release/.
        if(EXISTS "${tools_build}/mano_embed_locales.exe")
            set(exe_dir "${tools_build}")
        else()
            set(exe_dir "${tools_build}/Release")
        endif()
    else()
        set(exe_dir "${tools_build}")
    endif()

    if(NOT EXISTS "${exe_dir}/mano_embed_locales${exe_suffix}")
        mano_options_error(
            "error: mano_embed_locales not found under ${tools_build}.")
    endif()

    set(${out_locales}
        "${exe_dir}/mano_embed_locales${exe_suffix}"
        PARENT_SCOPE)
    set(${out_licenses}
        "${exe_dir}/mano_embed_licenses${exe_suffix}"
        PARENT_SCOPE)
endfunction()
