include("${CMAKE_CURRENT_LIST_DIR}/ShaderCommon.cmake")

set(MANO_INFERENCE_SHADER_DIR "${PROJECT_SOURCE_DIR}/inference/shaders")
set(MANO_INFERENCE_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/inference")

set(MANO_INFERENCE_SHADER_SOURCES
    "${MANO_INFERENCE_SHADER_DIR}/add.comp"
    "${MANO_INFERENCE_SHADER_DIR}/attention_kv.comp"
    "${MANO_INFERENCE_SHADER_DIR}/gather.comp"
    "${MANO_INFERENCE_SHADER_DIR}/kv_append.comp"
    "${MANO_INFERENCE_SHADER_DIR}/matmul.comp"
    "${MANO_INFERENCE_SHADER_DIR}/merge_heads.comp"
    "${MANO_INFERENCE_SHADER_DIR}/rms_norm.comp"
    "${MANO_INFERENCE_SHADER_DIR}/rope_1d.comp"
    "${MANO_INFERENCE_SHADER_DIR}/split_heads.comp"
    "${MANO_INFERENCE_SHADER_DIR}/swiglu.comp")

set(MANO_INFERENCE_GENERATED_SHADERS "")

foreach(source ${MANO_INFERENCE_SHADER_SOURCES})
    mano_add_shader_command("${source}" "${MANO_INFERENCE_GENERATED_DIR}" ""
                            cs_5_0 final)

    list(APPEND MANO_INFERENCE_GENERATED_SHADERS "${final}")
endforeach()

set(MANO_INFERENCE_SHADER_HEADER
    "${MANO_INFERENCE_GENERATED_DIR}/shaders_embedded.h")

add_custom_command(
    OUTPUT "${MANO_INFERENCE_SHADER_HEADER}"
    COMMAND
        "${CMAKE_COMMAND}" -P
        "${PROJECT_SOURCE_DIR}/cmake/InferenceEmbedShaders.cmake"
        "${MANO_INFERENCE_SHADER_HEADER}" "${MANO_SHADER_EMBED_MODE}"
        ${MANO_INFERENCE_GENERATED_SHADERS}
    DEPENDS ${MANO_INFERENCE_GENERATED_SHADERS}
            "${PROJECT_SOURCE_DIR}/cmake/InferenceEmbedShaders.cmake"
            "${PROJECT_SOURCE_DIR}/cmake/EmbedCommon.cmake"
    COMMENT "Embedding inference shaders"
    VERBATIM)

add_custom_target(mano_inference_shaders
                  DEPENDS "${MANO_INFERENCE_SHADER_HEADER}")

set(MANO_INFERENCE_GENERATED_HEADERS "${MANO_INFERENCE_SHADER_HEADER}")
