set(MANO_INFERENCE_SHADER_DIR "${PROJECT_SOURCE_DIR}/inference/shaders")
set(MANO_INFERENCE_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/inference")

file(GLOB MANO_INFERENCE_SHADER_SOURCES CONFIGURE_DEPENDS
     "${MANO_INFERENCE_SHADER_DIR}/*.comp")

if(WIN32)
    set(MANO_INFERENCE_EMBED_MODE binary)
else()
    set(MANO_INFERENCE_EMBED_MODE text)
endif()

set(MANO_INFERENCE_GENERATED_SHADERS "")

foreach(source ${MANO_INFERENCE_SHADER_SOURCES})
    get_filename_component(name "${source}" NAME)
    get_filename_component(stem "${source}" NAME_WE)
    set(spv "${MANO_INFERENCE_GENERATED_DIR}/${stem}.spv")

    if(MANO_INFERENCE_EMBED_MODE STREQUAL "binary")
        set(hlsl "${MANO_INFERENCE_GENERATED_DIR}/${stem}.hlsl")
        set(final "${MANO_INFERENCE_GENERATED_DIR}/${stem}.cso")

        add_custom_command(
            OUTPUT "${final}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "${MANO_INFERENCE_GENERATED_DIR}"
            COMMAND "${MANO_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -o
                    "${spv}" "${source}"
            COMMAND "${MANO_SPIRV_CROSS}" --hlsl --shader-model 50 "${spv}"
                    --output "${hlsl}"
            COMMAND "${MANO_FXC}" /nologo /T cs_5_0 /E main /O3 /Fo "${final}"
                    "${hlsl}"
            DEPENDS "${source}"
            COMMENT "Generating ${name} (DXBC)"
            VERBATIM)
    else()
        set(final "${MANO_INFERENCE_GENERATED_DIR}/${name}")

        add_custom_command(
            OUTPUT "${final}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "${MANO_INFERENCE_GENERATED_DIR}"
            COMMAND "${MANO_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -o
                    "${spv}" "${source}"
            COMMAND "${MANO_SPIRV_CROSS}" ${MANO_SPIRV_CROSS_FLAGS} "${spv}"
                    --output "${final}"
            DEPENDS "${source}"
            COMMENT "Generating ${name} (${MANO_SPIRV_CROSS_FLAGS})"
            VERBATIM)
    endif()
    list(APPEND MANO_INFERENCE_GENERATED_SHADERS "${final}")
endforeach()

set(MANO_INFERENCE_SHADER_HEADER
    "${MANO_INFERENCE_GENERATED_DIR}/shaders_embedded.h")

add_custom_command(
    OUTPUT "${MANO_INFERENCE_SHADER_HEADER}"
    COMMAND
        "${CMAKE_COMMAND}" -P
        "${PROJECT_SOURCE_DIR}/cmake/ManoInferenceEmbedShaders.cmake"
        "${MANO_INFERENCE_SHADER_HEADER}" "${MANO_INFERENCE_EMBED_MODE}"
        ${MANO_INFERENCE_GENERATED_SHADERS}
    DEPENDS ${MANO_INFERENCE_GENERATED_SHADERS}
            "${PROJECT_SOURCE_DIR}/cmake/ManoInferenceEmbedShaders.cmake"
    COMMENT "Embedding inference shaders"
    VERBATIM)

add_custom_target(mano_inference_shaders
                  DEPENDS "${MANO_INFERENCE_SHADER_HEADER}")

set(MANO_INFERENCE_GENERATED_HEADERS "${MANO_INFERENCE_SHADER_HEADER}")
