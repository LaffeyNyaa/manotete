# Android configure/build/package flow (--android).

# Locate the Android SDK.
function(mano_android_sdk_directory out)
    foreach(name IN ITEMS "ANDROID_HOME" "ANDROID_SDK_ROOT")
        set(value "$ENV{${name}}")

        if(value AND IS_DIRECTORY "${value}")
            set(${out}
                "${value}"
                PARENT_SCOPE)

            return()
        endif()
    endforeach()

    set(local_app_data "$ENV{LOCALAPPDATA}")

    if(local_app_data)
        set(fallback "${local_app_data}/Android/Sdk")

        if(IS_DIRECTORY "${fallback}")
            set(${out}
                "${fallback}"
                PARENT_SCOPE)

            return()
        endif()
    endif()

    mano_options_error("error: Android SDK not found; set ANDROID_HOME.")
endfunction()

# Pick the newest installed NDK, honoring an existing ANDROID_NDK_HOME.
function(mano_android_ndk_directory out sdk)
    foreach(name IN ITEMS "ANDROID_NDK_HOME" "ANDROID_NDK_ROOT" "NDK_ROOT")
        set(value "$ENV{${name}}")

        if(value AND EXISTS "${value}/build/cmake/android.toolchain.cmake")
            set(${out}
                "${value}"
                PARENT_SCOPE)

            return()
        endif()
    endforeach()

    set(ndk_root "${sdk}/ndk")

    if(NOT IS_DIRECTORY "${ndk_root}")
        mano_options_error(
            "error: no NDK directory found under the Android SDK at ${ndk_root}.\n       Install one with sdkmanager (e.g. 'ndk;27.3.13750724')."
        )
    endif()

    file(
        GLOB candidates
        LIST_DIRECTORIES true
        "${ndk_root}/*")

    set(best "")
    set(best_version "")

    foreach(candidate IN LISTS candidates)
        if(IS_DIRECTORY "${candidate}")
            get_filename_component(name "${candidate}" NAME)
            string(REGEX MATCHALL "[0-9]+" parts "${name}")
            list(LENGTH parts count)

            if(count GREATER 0)
                # Compare numerically component by component, padding with
                # zeros.
                set(key "")

                foreach(part IN LISTS parts)
                    string(LENGTH "${part}" width)
                    string(APPEND key "_${part}")
                endforeach()
                if(NOT best OR "${key}" STRGREATER "${best_version}")
                    set(best "${candidate}")
                    set(best_version "${key}")
                endif()
            endif()
        endif()
    endforeach()

    if(NOT best)
        mano_options_error("error: no NDK found under the Android SDK.")
    endif()

    set(${out}
        "${best}"
        PARENT_SCOPE)
endfunction()

# Resolve JAVA_HOME from the java executable on PATH.
function(mano_android_java_home out)
    set(existing "$ENV{JAVA_HOME}")

    if(existing)
        set(${out}
            "${existing}"
            PARENT_SCOPE)

        return()
    endif()

    find_program(java_executable java)

    if(NOT java_executable)
        mano_options_error(
            "error: java not found in PATH; a JDK 17+ is required.")
    endif()

    get_filename_component(java_dir "${java_executable}" DIRECTORY)
    get_filename_component(java_home "${java_dir}/../.." ABSOLUTE)

    set(${out}
        "${java_home}"
        PARENT_SCOPE)
endfunction()

# Fail early when the keystore lacks the game's signing alias.
function(mano_android_verify_keystore_alias java)
    set(store "$ENV{ANDROID_KEYSTORE_PATH}")
    set(password "$ENV{ANDROID_KEYSTORE_PASSWORD}")

    if(NOT store OR NOT password)
        mano_options_error(
            "error: ANDROID_KEYSTORE_PATH / ANDROID_KEYSTORE_PASSWORD must be set\n       to sign the APK."
        )
    endif()

    if(NOT EXISTS "${store}")
        mano_options_error("error: keystore file not found: ${store}")
    endif()

    if(WIN32)
        set(keytool "${java}/bin/keytool.exe")
    else()
        set(keytool "${java}/bin/keytool")
    endif()

    if(NOT EXISTS "${keytool}")
        set(keytool "keytool")
    endif()

    # The password travels as an environment reference, not an argv slot every
    # local process listing can read.
    mano_capture_command(
        output
        "${keytool}"
        "-list"
        "-keystore"
        "${store}"
        "-storepass:env"
        "ANDROID_KEYSTORE_PASSWORD"
        CWD
        "${CMAKE_SOURCE_DIR}")

    if(NOT MANO_LAST_EXIT_CODE EQUAL 0 OR NOT output MATCHES
                                          "${MANO_KEYSTORE_ALIAS}")
        mano_options_error(
            "error: keystore ${store} has no '${MANO_KEYSTORE_ALIAS}' alias.\n       Add it with keytool -genkeypair before building the APK."
        )
    endif()
endfunction()

# Escape a filesystem path for a Java properties value: backslash, colon, equals
# and space are syntax, and a line break cannot be escaped at all.
function(mano_android_properties_value out path)
    if(path MATCHES "\n|\r")
        mano_options_error("error: path cannot contain a line break: ${path}")
    endif()

    string(REPLACE "\\" "\\\\" text "${path}")
    string(REPLACE ":" "\\:" text "${text}")
    string(REPLACE "=" "\\=" text "${text}")
    string(REPLACE " " "\\ " text "${text}")

    set(${out}
        "${text}"
        PARENT_SCOPE)
endfunction()

# Add the checkout-specific SDL java path to the staged gradle.properties.
function(mano_android_write_gradle_properties apk root)
    mano_android_properties_value(sdl_dir
                                  "${root}/third_party/sdl3/android/java")

    # The committed apps/android/gradle.properties owns the shared settings and
    # staging already copied it; rewriting the whole file would shadow any edit
    # to it, so only the path that varies per machine is upserted.
    set(properties "${apk}/gradle.properties")
    set(lines "")

    if(EXISTS "${properties}")
        file(STRINGS "${properties}" lines)
    endif()

    list(FILTER lines EXCLUDE REGEX "^manoteteSdlJavaDir=")
    list(APPEND lines "manoteteSdlJavaDir=${sdl_dir}")
    list(JOIN lines "\n" text)
    file(WRITE "${properties}" "${text}\n")
endfunction()

function(mano_android_write_local_properties apk sdk)
    mano_android_properties_value(sdk_value "${sdk}")
    file(WRITE "${apk}/local.properties" "sdk.dir=${sdk_value}\n")
endfunction()

# Return the dynamic dependencies declared by a shared library.
function(mano_android_needed_libraries out readelf library)
    mano_capture_command(output "${readelf}" "-d" "${library}" CWD
                         "${CMAKE_SOURCE_DIR}")

    if(NOT MANO_LAST_EXIT_CODE EQUAL 0)
        mano_options_error(
            "error: could not read the dynamic dependencies of ${library}.")
    endif()

    set(result "")

    string(REGEX MATCHALL
                 "\\(NEEDED\\)[ \t]+Shared library: \\[[A-Za-z0-9_.-]+\\]"
                 matches "${output}")

    foreach(match IN LISTS matches)
        string(REGEX REPLACE "^.*\\[([A-Za-z0-9_.-]+)\\]$" "\\1" name
                             "${match}")

        list(APPEND result "${name}")
    endforeach()

    set(${out}
        "${result}"
        PARENT_SCOPE)
endfunction()

# Collect, depth first, every available shared library reachable from the entry
# library; fail on a dependency that is neither staged nor an Android system
# library.
function(mano_android_runtime_closure out entry directories readelf)
    set(available "")

    foreach(directory IN LISTS directories)
        file(
            GLOB libs
            LIST_DIRECTORIES false
            "${directory}/*.so")

        list(APPEND available ${libs})
    endforeach()

    set(available_names "")

    foreach(lib IN LISTS available)
        get_filename_component(name "${lib}" NAME)
        list(APPEND available_names "${name}")
    endforeach()

    set(wanted "")

    mano_android_closure_visit(wanted "${entry}" "${directories}" "${readelf}"
                               "${available_names}" "")

    set(${out}
        "${wanted}"
        PARENT_SCOPE)
endfunction()

set(MANO_ANDROID_SYSTEM_LIBRARIES
    "libc.so;libm.so;libdl.so;liblog.so;libandroid.so;libmediandk.so;libEGL.so;libGLESv1_CM.so;libGLESv2.so;libGLESv3.so;libOpenSLES.so;libvulkan.so;libnativewindow.so"
)

# Internal recursive walker: accumulates results in the output variable.
function(
    mano_android_closure_visit
    out
    entry
    directories
    readelf
    available_names
    wanted)
    get_filename_component(entry_name "${entry}" NAME)
    list(FIND wanted "${entry_name}" index)

    if(NOT index EQUAL -1)
        set(${out}
            "${wanted}"
            PARENT_SCOPE)

        return()
    endif()

    list(APPEND wanted "${entry_name}")
    mano_android_needed_libraries(needed "${readelf}" "${entry}")

    foreach(name IN LISTS needed)
        list(FIND wanted "${name}" index)

        if(NOT index EQUAL -1)
            continue()
        endif()
        list(FIND available_names "${name}" index)

        if(NOT index EQUAL -1)
            foreach(directory IN LISTS directories)
                if(EXISTS "${directory}/${name}")
                    mano_android_closure_visit(
                        wanted "${directory}/${name}" "${directories}"
                        "${readelf}" "${available_names}" "${wanted}")

                    set(wanted "${wanted}")
                    break()
                endif()
            endforeach()
        else()
            list(FIND MANO_ANDROID_SYSTEM_LIBRARIES "${name}" index)

            if(index EQUAL -1)
                mano_options_error(
                    "error: ${name} is needed at runtime but is not in the vcpkg install or the Android system libraries."
                )
            endif()
        endif()
    endforeach()

    set(${out}
        "${wanted}"
        PARENT_SCOPE)
endfunction()

# Strip staged shared libraries with the NDK llvm-strip tool.
function(mano_android_strip_shared_libraries destination ndk)
    if(WIN32)
        set(host "windows-x86_64")
        set(tool_name "llvm-strip.exe")
    else()
        set(host "linux-x86_64")
        set(tool_name "llvm-strip")
    endif()

    set(tool "${ndk}/toolchains/llvm/prebuilt/${host}/bin/${tool_name}")

    if(NOT EXISTS "${tool}")
        mano_options_error("error: llvm-strip not found at ${tool}")
    endif()

    file(
        GLOB libraries
        LIST_DIRECTORIES false
        "${destination}/*.so")

    list(SORT libraries)
    set(total_size 0)

    foreach(library IN LISTS libraries)
        mano_run_command("${tool}" "${library}" CWD "${destination}")

        if(NOT MANO_LAST_EXIT_CODE EQUAL 0)
            mano_options_error("error: llvm-strip failed for ${library}")
        endif()
        file(SIZE "${library}" size)
        math(EXPR total_size "${total_size} + ${size}")
    endforeach()

    math(EXPR size_mb "${total_size} / 1048576")
    list(LENGTH libraries count)
    message(STATUS "strip: ${count} shared libraries (${size_mb} MB)")
endfunction()

# Collect the shared libraries the APK must ship.
function(mano_android_stage_jni_libs apk build_directory configuration ndk)
    set(installed "${build_directory}/vcpkg_installed/${MANO_TRIPLET_ANDROID}")

    if(configuration STREQUAL "Debug")
        set(libraries "${installed}/debug/lib")
        set(build_type "Debug")
    else()
        set(libraries "${installed}/lib")
        set(build_type "Release")
    endif()

    if(NOT IS_DIRECTORY "${libraries}")
        mano_options_error(
            "error: vcpkg library directory ${libraries} is missing.")
    endif()

    set(main_library "${build_directory}/obj/libmain.so")

    if(NOT EXISTS "${main_library}")
        mano_options_error(
            "error: libmain.so was not produced by the build (expected ${main_library})."
        )
    endif()

    set(destination "${apk}/app/libs/${MANO_ANDROID_ABI}")
    file(MAKE_DIRECTORY "${destination}")

    if(WIN32)
        set(host "windows-x86_64")
        set(readelf_name "llvm-readelf.exe")
    else()
        set(host "linux-x86_64")
        set(readelf_name "llvm-readelf")
    endif()

    set(readelf "${ndk}/toolchains/llvm/prebuilt/${host}/bin/${readelf_name}")

    mano_android_runtime_closure(wanted "${main_library}" "${libraries}"
                                 "${readelf}")

    list(REMOVE_ITEM wanted "${MANO_ANDROID_ABI}")
    get_filename_component(main_name "${main_library}" NAME)
    list(REMOVE_ITEM wanted "${main_name}")

    file(COPY_FILE "${main_library}" "${destination}/${main_name}")
    set(copied 1)

    foreach(name IN LISTS wanted)
        file(COPY_FILE "${libraries}/${name}" "${destination}/${name}")
        math(EXPR copied "${copied} + 1")
    endforeach()

    message(STATUS "jniLibs: ${copied} shared libraries under ${destination}")

    if(build_type STREQUAL "Release")
        mano_android_strip_shared_libraries("${destination}" "${ndk}")
    endif()
endfunction()

# Copy game assets (excluding models) into the APK and write the list.
function(mano_android_stage_assets apk root)
    set(source "${root}/assets")
    set(destination "${apk}/app/src/main/assets")
    file(MAKE_DIRECTORY "${destination}")

    file(
        GLOB_RECURSE paths
        LIST_DIRECTORIES true
        RELATIVE "${source}"
        "${source}/*")

    set(entries "")

    foreach(relative IN LISTS paths)
        if(relative MATCHES "^models/")
            continue()
        endif()
        if(IS_DIRECTORY "${source}/${relative}")
            file(MAKE_DIRECTORY "${destination}/${relative}")
            continue()
        endif()
        file(COPY_FILE "${source}/${relative}" "${destination}/${relative}")
        string(REPLACE "\\" "/" posix "${relative}")
        list(APPEND entries "${posix}")
    endforeach()

    # The APK packs no separate license files: every text is compiled into the
    # binary and shown by the About screen, and the source distributed with the
    # APK covers the license terms and the written offer, so a second copy
    # inside the package would only add weight.
    list(JOIN entries "\n" text)
    file(WRITE "${destination}/assets.list" "${text}\n")
    list(LENGTH entries count)
    message(STATUS "assets: ${count} files staged")
endfunction()

# Assemble the Gradle project from the template and build outputs.
function(
    mano_android_stage_apk_project
    out_apk
    root
    build_directory
    sdk
    ndk
    configuration)
    set(apk "${build_directory}/apk")

    if(EXISTS "${apk}")
        file(REMOVE_RECURSE "${apk}")
    endif()

    file(MAKE_DIRECTORY "${apk}")
    file(COPY "${root}/apps/android/" DESTINATION "${apk}")
    mano_android_write_gradle_properties("${apk}" "${root}")
    mano_android_write_local_properties("${apk}" "${sdk}")

    mano_android_stage_jni_libs("${apk}" "${build_directory}"
                                "${configuration}" "${ndk}")

    mano_android_stage_assets("${apk}" "${root}")

    set(${out_apk}
        "${apk}"
        PARENT_SCOPE)
endfunction()

function(mano_android_flow root configuration embed_locales_exe
         embed_licenses_exe)
    mano_android_sdk_directory(sdk)
    mano_android_ndk_directory(ndk "${sdk}")
    mano_android_java_home(java)
    mano_android_verify_keystore_alias("${java}")
    message(STATUS "android: sdk=${sdk}")
    message(STATUS "android: ndk=${ndk}")
    message(STATUS "android: java=${java}")

    string(TOLOWER "${configuration}" configuration_lower)
    set(build_directory "${root}/build/android-${configuration_lower}")
    set(label "android / ${configuration} / ${MANO_TRIPLET_ANDROID}")

    mano_environment_vcpkg_toolchain_file(vcpkg_toolchain)

    set(configure_cmd
        "${CMAKE_COMMAND}"
        "-S"
        "${root}"
        "-B"
        "${build_directory}"
        "-G"
        "Ninja"
        "-DCMAKE_TOOLCHAIN_FILE=${vcpkg_toolchain}"
        "-DVCPKG_CHAINLOAD_TOOLCHAIN_FILE=${ndk}/build/cmake/android.toolchain.cmake"
        "-DVCPKG_TARGET_TRIPLET=${MANO_TRIPLET_ANDROID}"
        "-DVCPKG_OVERLAY_TRIPLETS=${root}/cmake/triplets"
        "-DVCPKG_OVERLAY_PORTS=${root}/cmake/overlay-ports"
        "-DCMAKE_BUILD_TYPE=${configuration}"
        "-DANDROID_PLATFORM=${MANO_ANDROID_PLATFORM}"
        "-DANDROID_ABI=${MANO_ANDROID_ABI}"
        # 16 KB page sizes are a Google Play requirement for apps targeting API
        # 35+, and the NDK's linker still defaults to 4 KB.
        "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384"
        "-DCMAKE_MODULE_LINKER_FLAGS=-Wl,-z,max-page-size=16384"
        # The NDK's own toolchain files still declare a pre-3.10 minimum, so
        # every modern CMake flags them as deprecated; -W replaces the
        # deprecated CMAKE_WARN_DEPRECATED variable.
        "-Wno-deprecated"
        "-DMANO_EMBED_LOCALES_EXE=${embed_locales_exe}"
        "-DMANO_EMBED_LICENSES_EXE=${embed_licenses_exe}")

    # The NDK toolchain locates the compiler through these variables.
    set(ENV{ANDROID_NDK_HOME} "${ndk}")
    set(ENV{ANDROID_PLATFORM} "${MANO_ANDROID_PLATFORM}")
    set(ENV{ANDROID_ABI} "${MANO_ANDROID_ABI}")

    string(TIMESTAMP start_time "%s")
    message(STATUS "[1/4] configure  ${label}")
    mano_run_command(${configure_cmd} CWD "${root}")

    if(NOT MANO_LAST_EXIT_CODE EQUAL 0)
        mano_options_error(
            "\n!!! configure failed for ${label} (exit ${MANO_LAST_EXIT_CODE})")
    endif()

    message(STATUS "[2/4] build      ${label}")

    mano_run_command(
        "${CMAKE_COMMAND}"
        "--build"
        "${build_directory}"
        "--target"
        "main"
        "--parallel"
        CWD
        "${root}")

    if(NOT MANO_LAST_EXIT_CODE EQUAL 0)
        mano_options_error(
            "\n!!! build failed for ${label} (exit ${MANO_LAST_EXIT_CODE})")
    endif()

    message(STATUS "[3/4] stage      ${label}")

    mano_android_stage_apk_project(apk "${root}" "${build_directory}" "${sdk}"
                                   "${ndk}" "${configuration}")

    message(STATUS "[4/4] gradle     ${label}")

    if(configuration STREQUAL "Debug")
        set(build_type "Debug")
    else()
        set(build_type "Release")
    endif()

    set(ENV{JAVA_HOME} "${java}")

    if(WIN32)
        set(gradle "${apk}/gradlew.bat")
    else()
        set(gradle "${apk}/gradlew")
    endif()

    mano_run_command("${gradle}" "assemble${build_type}" "--no-daemon" CWD
                     "${apk}")

    if(NOT MANO_LAST_EXIT_CODE EQUAL 0)
        mano_options_error(
            "\n!!! gradle build failed (exit ${MANO_LAST_EXIT_CODE})")
    endif()

    file(
        GLOB apks
        LIST_DIRECTORIES false
        "${apk}/app/build/outputs/apk/${configuration_lower}/*.apk")

    if(NOT apks)
        mano_options_error(
            "error: no APK found under ${apk}/app/build/outputs/apk/${configuration_lower}"
        )
    endif()

    list(GET apks 0 produced)
    set(final "${build_directory}/dist/manotete-${configuration_lower}.apk")
    file(MAKE_DIRECTORY "${build_directory}/dist")
    file(COPY_FILE "${produced}" "${final}")

    string(TIMESTAMP end_time "%s")
    math(EXPR elapsed "${end_time} - ${start_time}")
    mano_format_duration(elapsed_text "${elapsed}")
    message(STATUS "\nsuccess: built ${label} in ${elapsed_text}")
    message(STATUS "apk: ${final} (${MANO_ANDROID_PACKAGE_NAME})")
endfunction()
