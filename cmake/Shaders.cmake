include("${CMAKE_CURRENT_LIST_DIR}/ShaderCommon.cmake")

set(MANO_ENGINE_SHADER_DIR "${PROJECT_SOURCE_DIR}/engine/shaders")
set(MANO_ENGINE_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")

set(MANO_ENGINE_SHADER_SOURCES "${MANO_ENGINE_SHADER_DIR}/ui.frag"
                               "${MANO_ENGINE_SHADER_DIR}/ui.vert")

mano_find_shader_tool(glslang glslangValidator MANO_GLSLANG_VALIDATOR)
mano_find_shader_tool(spirv-cross spirv-cross MANO_SPIRV_CROSS)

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
    get_filename_component(extension "${source}" EXT)

    # A vertex and its fragment shader share a stem (ui.vert and ui.frag); mark
    # the vertex so every intermediate stays unique in every embed mode.
    if(extension STREQUAL ".vert")
        set(suffix "_vert")
        set(profile vs_5_0)
    else()
        set(suffix "")
        set(profile ps_5_0)
    endif()
    mano_add_shader_command("${source}" "${MANO_ENGINE_GENERATED_DIR}"
                            "${suffix}" "${profile}" final)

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

    set(MANO_ENGINE_EMBED_ARGS "-" "mano_engine_shaders")
endif()

add_custom_command(
    OUTPUT "${MANO_ENGINE_SHADER_HEADER}" ${MANO_ENGINE_SHADER_GENERATED_SOURCE}
    COMMAND
        "${CMAKE_COMMAND}" -P "${MANO_ENGINE_EMBED_SCRIPT}"
        "${MANO_ENGINE_SHADER_HEADER}" ${MANO_ENGINE_EMBED_ARGS}
        ${MANO_ENGINE_GENERATED_SHADERS}
    DEPENDS ${MANO_ENGINE_GENERATED_SHADERS} "${MANO_ENGINE_EMBED_SCRIPT}"
            "${PROJECT_SOURCE_DIR}/cmake/EmbedCommon.cmake"
    COMMENT "Embedding shaders"
    VERBATIM)

add_custom_target(
    mano_engine_shaders DEPENDS "${MANO_ENGINE_SHADER_HEADER}"
                                ${MANO_ENGINE_SHADER_GENERATED_SOURCE})

if(MANO_SHADER_EMBED_MODE STREQUAL binary)
    list(APPEND MANO_ENGINE_GENERATED_SOURCES
         "${MANO_ENGINE_SHADER_GENERATED_SOURCE}")
endif()
