# Native host configure/build/test flow.

# Return the toolchain path recorded in an existing CMake cache.
function(mano_native_recorded_toolchain_file out cache_file)
    set(result "")

    if(EXISTS "${cache_file}")
        file(STRINGS "${cache_file}" lines
             REGEX "^CMAKE_TOOLCHAIN_FILE:FILEPATH=")

        foreach(line IN LISTS lines)
            string(REPLACE "CMAKE_TOOLCHAIN_FILE:FILEPATH=" "" path "${line}")
            string(REPLACE "\\" "/" path "${path}")
            set(result "${path}")
            break()
        endforeach()
    endif()

    set(${out}
        "${result}"
        PARENT_SCOPE)
endfunction()

function(
    mano_native_flow
    root
    toolchain_name
    configuration
    inference
    run_tests
    embed_locales_exe
    embed_licenses_exe)
    mano_options_toolchain_field(name "1")
    mano_options_toolchain_field(multi_config "2")
    mano_options_toolchain_field(generator "3")
    mano_options_toolchain_field(extras "4")
    mano_options_toolchain_field(compilers "5")

    string(TOLOWER "${configuration}" configuration_lower)
    set(build_directory "build/${name}-${configuration_lower}")

    mano_environment_vcpkg_toolchain_file(vcpkg_toolchain)
    mano_environment_triplet_arguments(triplet "${root}")

    set(triplet_display "")

    foreach(arg IN LISTS triplet)
        if(arg MATCHES "^-DVCPKG_TARGET_TRIPLET=")
            set(triplet_display " / ${CMAKE_MATCH_0}")

            string(REPLACE "-DVCPKG_TARGET_TRIPLET=" "" triplet_display
                           "${triplet_display}")
        endif()
    endforeach()

    if(inference)
        set(inference_label "+ inference")
    else()
        set(inference_label "- inference")
    endif()

    set(label
        "${name} / ${configuration} / ${generator}${triplet_display} / ${inference_label}"
    )

    set(configure_cmd "${CMAKE_COMMAND}" "-S" "${root}" "-B"
                      "${root}/${build_directory}")

    if(NOT multi_config)
        # Single-config Ninja builds take the configuration on the configure
        # line; multi-config generators take it on the build line instead.
        list(APPEND configure_cmd "-DCMAKE_BUILD_TYPE=${configuration}")
    endif()

    list(APPEND configure_cmd "-G" "${generator}")

    if(NOT extras STREQUAL "")
        list(APPEND configure_cmd "-A" "${extras}")
    endif()

    list(APPEND configure_cmd ${triplet}
         "-DVCPKG_OVERLAY_PORTS=${root}/cmake/overlay-ports")

    if(inference)
        list(APPEND configure_cmd "-DMANO_BUILD_INFERENCE=ON")
    else()
        list(APPEND configure_cmd "-DMANO_BUILD_INFERENCE=OFF")
    endif()

    if(run_tests)
        list(APPEND configure_cmd "-DMANO_BUILD_TESTS=ON")
    else()
        list(APPEND configure_cmd "-DMANO_BUILD_TESTS=OFF")
    endif()

    list(APPEND configure_cmd "-DMANO_EMBED_LOCALES_EXE=${embed_locales_exe}"
         "-DMANO_EMBED_LICENSES_EXE=${embed_licenses_exe}")

    set(cache_file "${root}/${build_directory}/CMakeCache.txt")

    if(NOT EXISTS "${cache_file}")
        list(APPEND configure_cmd "-DCMAKE_TOOLCHAIN_FILE=${vcpkg_toolchain}")
    else()
        # A configured build directory already records the vcpkg toolchain file,
        # and passing it again only makes CMake report the variable as unused.
        # The cache keeps the toolchain file it first saw; a moved VCPKG_ROOT
        # would otherwise mix two vcpkg trees into one build unnoticed.
        set(vcpkg_root "$ENV{VCPKG_ROOT}")

        cmake_path(CONVERT "${vcpkg_root}" TO_CMAKE_PATH_LIST expected
                   NORMALIZE)

        string(APPEND expected "/scripts/buildsystems/vcpkg.cmake")
        mano_native_recorded_toolchain_file(recorded "${cache_file}")

        if(recorded)
            string(TOLOWER "${recorded}" recorded_lower)
            string(TOLOWER "${expected}" expected_lower)

            if(NOT recorded_lower STREQUAL expected_lower)
                mano_options_error(
                    "error: ${build_directory} was configured with a different vcpkg\n       toolchain (${recorded}).\n       Delete the build directory, or restore VCPKG_ROOT."
                )
            endif()
        endif()
    endif()

    list(APPEND configure_cmd ${compilers})

    string(TIMESTAMP start_time "%s")
    message(STATUS "[1/3] configure  ${label}")
    mano_run_command(${configure_cmd} CWD "${root}")

    if(NOT MANO_LAST_EXIT_CODE EQUAL 0)
        mano_options_error(
            "\n!!! configure failed for ${label} (exit ${MANO_LAST_EXIT_CODE})")
    endif()

    set(build_cmd "${CMAKE_COMMAND}" "--build" "${root}/${build_directory}"
                  "--parallel")

    if(multi_config)
        list(APPEND build_cmd "--config" "${configuration}")
    endif()

    message(STATUS "[2/3] build      ${label}")
    mano_run_command(${build_cmd} CWD "${root}")

    if(NOT MANO_LAST_EXIT_CODE EQUAL 0)
        mano_options_error(
            "\n!!! build failed for ${label} (exit ${MANO_LAST_EXIT_CODE})")
    endif()

    if(run_tests)
        message(STATUS "[3/3] test       ${label}")
        set(list_cmd "ctest" "--test-dir" "${root}/${build_directory}" "-N")

        if(multi_config)
            list(APPEND list_cmd "-C" "${configuration}")
        endif()
        mano_capture_command(listing ${list_cmd} CWD "${root}")

        # --no-tests=ignore alone lets a build that registered no suite pass as
        # success, so count the suite first and treat an empty one as an error
        # rather than a green run.
        string(REGEX MATCHALL "(^|\n)[ \t]*Test #[0-9]+:" test_matches
                     "${listing}")

        list(LENGTH test_matches found)

        if(NOT MANO_LAST_EXIT_CODE EQUAL 0 OR found EQUAL 0)
            mano_options_error(
                "error: ${build_directory} lists no tests although the build asked\n       for them; a misfired add_test path is worse than a red run."
            )
        endif()
        set(test_cmd "ctest" "--test-dir" "${root}/${build_directory}"
                     "--output-on-failure" "--no-tests=ignore")

        if(multi_config)
            list(APPEND test_cmd "-C" "${configuration}")
        endif()
        mano_run_command(${test_cmd} CWD "${root}")

        if(NOT MANO_LAST_EXIT_CODE EQUAL 0)
            mano_options_error(
                "\n!!! tests failed for ${label} (exit ${MANO_LAST_EXIT_CODE})")
        endif()
    endif()

    string(TIMESTAMP end_time "%s")
    math(EXPR elapsed "${end_time} - ${start_time}")
    mano_format_duration(elapsed_text "${elapsed}")
    message(STATUS "\nsuccess: built ${label} in '${build_directory}'")
    message(STATUS "dist: ${build_directory}/dist")
    message(STATUS "elapsed: ${elapsed_text}")
endfunction()
