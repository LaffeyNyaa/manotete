set(MANO_ENGINE_SHADER_DIR "${PROJECT_SOURCE_DIR}/engine/shaders")
set(MANO_ENGINE_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")

set(MANO_ENGINE_SHADER_SOURCES "${MANO_ENGINE_SHADER_DIR}/ui.frag"
                               "${MANO_ENGINE_SHADER_DIR}/ui.vert")

# Host-scoped build tools live under the host triplet directory, whose name the
# toolchain does not expose; match any triplet directory instead.
if(DEFINED VCPKG_INSTALLED_DIR)
    set(MANO_ENGINE_TOOLS_ROOT "${VCPKG_INSTALLED_DIR}")
else()
    set(MANO_ENGINE_TOOLS_ROOT "${CMAKE_BINARY_DIR}/vcpkg_installed")
endif()

set(MANO_GLSLANG_VALIDATOR "")

file(GLOB MANO_GLSLANG_CANDIDATES
     "${MANO_ENGINE_TOOLS_ROOT}/*/tools/glslang/glslangValidator*")

foreach(candidate ${MANO_GLSLANG_CANDIDATES})
    if(EXISTS "${candidate}")
        set(MANO_GLSLANG_VALIDATOR "${candidate}")
        break()
    endif()
endforeach()

if(NOT MANO_GLSLANG_VALIDATOR)
    find_program(MANO_GLSLANG_VALIDATOR glslangValidator)
endif()

set(MANO_SPIRV_CROSS "")

file(GLOB MANO_SPIRV_CROSS_CANDIDATES
     "${MANO_ENGINE_TOOLS_ROOT}/*/tools/spirv-cross/spirv-cross*")

foreach(candidate ${MANO_SPIRV_CROSS_CANDIDATES})
    if(EXISTS "${candidate}")
        set(MANO_SPIRV_CROSS "${candidate}")
        break()
    endif()
endforeach()

if(NOT MANO_SPIRV_CROSS)
    find_program(MANO_SPIRV_CROSS spirv-cross)
endif()

if(NOT MANO_GLSLANG_VALIDATOR)
    message(
        FATAL_ERROR
            "glslangValidator was not found; install the vcpkg glslang port")
endif()

if(NOT MANO_SPIRV_CROSS)
    message(
        FATAL_ERROR
            "spirv-cross was not found; install the vcpkg spirv-cross port")
endif()

# VCPKG_TARGET_IS_* flags are internal to port builds, so platform selection
# uses the plain CMake macros instead; both are valid after project().
if(ANDROID)
    set(MANO_SHADER_EMBED_MODE text)
    set(MANO_SPIRV_CROSS_FLAGS --es --version 310)
elseif(WIN32)
    set(MANO_FXC
        ""
        CACHE FILEPATH "Path to fxc.exe for shader precompilation")

    if(NOT MANO_FXC)
        find_program(
            MANO_FXC
            NAMES fxc
            HINTS "$ENV{WindowsSdkDir}bin/$ENV{WindowsSDKVersion}x64"
                  "$ENV{WindowsSdkDir}bin/$ENV{WindowsSDKVersion}x86")
    endif()
    if(NOT MANO_FXC)
        # Some SDKs install outside the standard directory; sweep both.
        file(
            GLOB
            MANO_FXC_CANDIDATES
            "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/fxc.exe"
            "C:/Program Files (x86)/Windows Kits/10/bin/*/x86/fxc.exe"
            "E:/Windows SDK/bin/*/x64/fxc.exe"
            "E:/Windows SDK/bin/*/x86/fxc.exe")

        foreach(candidate ${MANO_FXC_CANDIDATES})
            if(EXISTS "${candidate}")
                set(MANO_FXC "${candidate}")
                break()
            endif()
        endforeach()
    endif()
    if(NOT MANO_FXC)
        message(
            FATAL_ERROR
                "fxc.exe was not found; a Windows SDK is required to precompile shaders to DXBC (or pass -DMANO_FXC=<path>)"
        )
    endif()
    set(MANO_SHADER_EMBED_MODE binary)
else()
    set(MANO_SHADER_EMBED_MODE text)
    set(MANO_SPIRV_CROSS_FLAGS --version 440)
endif()

set(MANO_ENGINE_GENERATED_SHADERS "")

foreach(source ${MANO_ENGINE_SHADER_SOURCES})
    get_filename_component(name "${source}" NAME)
    get_filename_component(stem "${source}" NAME_WE)
    get_filename_component(extension "${source}" EXT)

    # A vertex and its fragment shader share a stem (ui.vert and ui.frag); mark
    # the vertex so every intermediate stays unique in every embed mode.
    if(extension STREQUAL ".vert")
        set(suffix "_vert")
    else()
        set(suffix "")
    endif()
    set(spv "${MANO_ENGINE_GENERATED_DIR}/${stem}${suffix}.spv")

    if(MANO_SHADER_EMBED_MODE STREQUAL binary)
        if(extension STREQUAL ".vert")
            set(target_profile vs_5_0)
        else()
            set(target_profile ps_5_0)
        endif()
        set(hlsl "${MANO_ENGINE_GENERATED_DIR}/${stem}${suffix}.hlsl")
        set(final "${MANO_ENGINE_GENERATED_DIR}/${stem}${suffix}.cso")

        add_custom_command(
            OUTPUT "${final}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "${MANO_ENGINE_GENERATED_DIR}"
            COMMAND "${MANO_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -o
                    "${spv}" "${source}"
            COMMAND "${MANO_SPIRV_CROSS}" --hlsl --shader-model 50 "${spv}"
                    --output "${hlsl}"
            COMMAND "${MANO_FXC}" /nologo /T ${target_profile} /E main /O3 /Fo
                    "${final}" "${hlsl}"
            BYPRODUCTS "${spv}" "${hlsl}"
            DEPENDS "${source}"
            COMMENT "Generating ${name} (DXBC)"
            VERBATIM)
    else()
        set(final "${MANO_ENGINE_GENERATED_DIR}/${name}")

        add_custom_command(
            OUTPUT "${final}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "${MANO_ENGINE_GENERATED_DIR}"
            COMMAND "${MANO_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -o
                    "${spv}" "${source}"
            COMMAND "${MANO_SPIRV_CROSS}" ${MANO_SPIRV_CROSS_FLAGS} "${spv}"
                    --output "${final}"
            BYPRODUCTS "${spv}"
            DEPENDS "${source}"
            COMMENT "Generating ${name} (${MANO_SPIRV_CROSS_FLAGS})"
            VERBATIM)
    endif()
    list(APPEND MANO_ENGINE_GENERATED_SHADERS "${final}")
endforeach()

set(MANO_ENGINE_SHADER_HEADER "${MANO_ENGINE_GENERATED_DIR}/shaders_embedded.h")

if(MANO_SHADER_EMBED_MODE STREQUAL binary)
    set(MANO_ENGINE_EMBED_SCRIPT
        "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake")

    # DXBC blobs are only read by engine translation units, so one external
    # definition in a generated source keeps every compiled shader a single
    # instance; the inference module embeds its own shaders separately.
    set(MANO_ENGINE_SHADER_GENERATED_SOURCE
        "${MANO_ENGINE_GENERATED_DIR}/shaders_embedded.c")

    set(MANO_ENGINE_EMBED_ARGS "${MANO_ENGINE_SHADER_GENERATED_SOURCE}"
                               "mano_engine_shaders" "_cso")
else()
    set(MANO_ENGINE_EMBED_SCRIPT "${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake")

    set(MANO_ENGINE_EMBED_ARGS "-")
endif()

add_custom_command(
    OUTPUT "${MANO_ENGINE_SHADER_HEADER}" ${MANO_ENGINE_SHADER_GENERATED_SOURCE}
    COMMAND
        "${CMAKE_COMMAND}" -P "${MANO_ENGINE_EMBED_SCRIPT}"
        "${MANO_ENGINE_SHADER_HEADER}" ${MANO_ENGINE_EMBED_ARGS}
        ${MANO_ENGINE_GENERATED_SHADERS}
    DEPENDS ${MANO_ENGINE_GENERATED_SHADERS} "${MANO_ENGINE_EMBED_SCRIPT}"
    COMMENT "Embedding shaders"
    VERBATIM)

add_custom_target(
    mano_engine_shaders DEPENDS "${MANO_ENGINE_SHADER_HEADER}"
                                ${MANO_ENGINE_SHADER_GENERATED_SOURCE})

set(MANO_ENGINE_GENERATED_HEADERS "${MANO_ENGINE_SHADER_HEADER}")

if(MANO_SHADER_EMBED_MODE STREQUAL binary)
    list(APPEND MANO_ENGINE_GENERATED_SOURCES
         "${MANO_ENGINE_SHADER_GENERATED_SOURCE}")
endif()
