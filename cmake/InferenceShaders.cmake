set(MANOTETE_INFERENCE_SHADER_DIR "${PROJECT_SOURCE_DIR}/inference/shaders")
set(MANOTETE_INFERENCE_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/inference")

set(MANOTETE_INFERENCE_SHADER_SOURCES
    "${MANOTETE_INFERENCE_SHADER_DIR}/add.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/attention_kv.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/attention_swa.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/bias_add.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/broadcast_row.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/clamp.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/col_stats.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/conv1d.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/conv_transpose_1d.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/copy.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/fill.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/gather.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/gelu.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/kv_append.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/layer_norm.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/matmul.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/merge_heads.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/mul_broadcast.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/relu.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/rms_norm.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/rope_1d.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/rope_mrope.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/sigmoid.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/snake.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/softmax.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/split_heads.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/swiglu.comp"
    "${MANOTETE_INFERENCE_SHADER_DIR}/tanh.comp")

if(WIN32)
    set(MANOTETE_INFERENCE_EMBED_MODE binary)
else()
    set(MANOTETE_INFERENCE_EMBED_MODE text)
endif()

set(MANOTETE_INFERENCE_GENERATED_SHADERS "")

foreach(source ${MANOTETE_INFERENCE_SHADER_SOURCES})
    get_filename_component(name "${source}" NAME)
    get_filename_component(stem "${source}" NAME_WE)
    set(spv "${MANOTETE_INFERENCE_GENERATED_DIR}/${stem}.spv")

    if(MANOTETE_INFERENCE_EMBED_MODE STREQUAL "binary")
        set(hlsl "${MANOTETE_INFERENCE_GENERATED_DIR}/${stem}.hlsl")
        set(final "${MANOTETE_INFERENCE_GENERATED_DIR}/${stem}.cso")

        add_custom_command(
            OUTPUT "${final}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "${MANOTETE_INFERENCE_GENERATED_DIR}"
            COMMAND "${MANOTETE_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -o
                    "${spv}" "${source}"
            COMMAND "${MANOTETE_SPIRV_CROSS}" --hlsl --shader-model 50 "${spv}"
                    --output "${hlsl}"
            COMMAND "${MANOTETE_FXC}" /nologo /T cs_5_0 /E main /O3 /Fo
                    "${final}" "${hlsl}"
            DEPENDS "${source}"
            COMMENT "Generating ${name} (DXBC)"
            VERBATIM)
    else()
        set(final "${MANOTETE_INFERENCE_GENERATED_DIR}/${name}")

        add_custom_command(
            OUTPUT "${final}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "${MANOTETE_INFERENCE_GENERATED_DIR}"
            COMMAND "${MANOTETE_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -o
                    "${spv}" "${source}"
            COMMAND "${MANOTETE_SPIRV_CROSS}" ${MANOTETE_SPIRV_CROSS_FLAGS}
                    "${spv}" --output "${final}"
            DEPENDS "${source}"
            COMMENT "Generating ${name} (${MANOTETE_SPIRV_CROSS_FLAGS})"
            VERBATIM)
    endif()
    list(APPEND MANOTETE_INFERENCE_GENERATED_SHADERS "${final}")
endforeach()

set(MANOTETE_INFERENCE_SHADER_HEADER
    "${MANOTETE_INFERENCE_GENERATED_DIR}/shaders_embedded.h")

add_custom_command(
    OUTPUT "${MANOTETE_INFERENCE_SHADER_HEADER}"
    COMMAND
        "${CMAKE_COMMAND}" -P
        "${PROJECT_SOURCE_DIR}/cmake/InferenceEmbedShaders.cmake"
        "${MANOTETE_INFERENCE_SHADER_HEADER}" "${MANOTETE_INFERENCE_EMBED_MODE}"
        ${MANOTETE_INFERENCE_GENERATED_SHADERS}
    DEPENDS ${MANOTETE_INFERENCE_GENERATED_SHADERS}
            "${PROJECT_SOURCE_DIR}/cmake/InferenceEmbedShaders.cmake"
    COMMENT "Embedding inference shaders"
    VERBATIM)

add_custom_target(manotete_inference_shaders
                  DEPENDS "${MANOTETE_INFERENCE_SHADER_HEADER}")

set(MANOTETE_INFERENCE_GENERATED_HEADERS "${MANOTETE_INFERENCE_SHADER_HEADER}")
