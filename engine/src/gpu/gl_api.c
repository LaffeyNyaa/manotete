#include "manotete/engine/gpu/gl_api.h"

#if !defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/gl_api_types.h"

#include "locales_embedded.h"

// One program stage to compile: its GL type, the borrowed source text and the
// label the log names it by.
typedef struct mano_gl_shader_stage {
    uint32_t type;
    const char *source;
    size_t source_size;
    const char *label;
} mano_gl_shader_stage_t;

static void log_shader_create_failed(const char *label, uint32_t type,
                                     uint32_t error) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                          mano_i18n_embedded_key_logGlShaderCreateFailed, label,
                          (unsigned int)type, (unsigned int)error);
}

static void log_shader_compile_failed(const char *label, const char *text) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                          mano_i18n_embedded_key_logGlShaderCompileFailed,
                          label, text);
}

// The compile log arrives as a fixed buffer whose tail is zeroed, so the text
// handed to the log is a C string already.
static uint32_t shader_create(const mano_gl_api_t *api,
                              mano_gl_shader_stage_t stage) {
    const uint32_t shader = api->create_shader(stage.type);

    if (shader == 0U) {
        log_shader_create_failed(stage.label, stage.type, api->get_error());
        return 0U;
    }

    const int length = (int)stage.source_size;

    api->shader_source(shader, 1, &stage.source, &length);
    api->compile_shader(shader);

    int status = 0;

    api->get_shader_iv(shader, MANO_GL_COMPILE_STATUS, &status);

    if (status == 0) {
        char log[1024] = {0};
        int info_length = 0;

        api->get_shader_info_log(shader, (int)sizeof(log), &info_length, log);

        log_shader_compile_failed(stage.label, log);

        api->delete_shader(shader);
        return 0U;
    }

    return shader;
}

uint32_t mano_gl_program_create(const mano_gl_api_t *api,
                                mano_gl_shader_sources_t sources) {
    if (api == NULL || api->create_shader == NULL ||
        api->shader_source == NULL || api->compile_shader == NULL ||
        api->get_shader_iv == NULL || api->get_shader_info_log == NULL ||
        api->delete_shader == NULL || api->create_program == NULL ||
        api->attach_shader == NULL || api->link_program == NULL ||
        api->get_program_iv == NULL || api->get_program_info_log == NULL ||
        api->delete_program == NULL || api->get_error == NULL) {
        return 0U;
    }

    const mano_gl_shader_stage_t vertex_stage = {
        .type = MANO_GL_VERTEX_SHADER,
        .source = sources.vertex_text,
        .source_size = sources.vertex_size,
        .label = "vertex",
    };

    const uint32_t vertex = shader_create(api, vertex_stage);

    if (vertex == 0U) {
        return 0U;
    }

    const mano_gl_shader_stage_t fragment_stage = {
        .type = MANO_GL_FRAGMENT_SHADER,
        .source = sources.fragment_text,
        .source_size = sources.fragment_size,
        .label = "fragment",
    };

    const uint32_t fragment = shader_create(api, fragment_stage);

    if (fragment == 0U) {
        api->delete_shader(vertex);
        return 0U;
    }

    const uint32_t program = api->create_program();

    if (program == 0U) {
        mano_log_message(MANO_LOG_LEVEL_ERROR,
                         mano_i18n_embedded_key_logGlProgramCreateFailed);

        api->delete_shader(vertex);
        api->delete_shader(fragment);
        return 0U;
    }

    api->attach_shader(program, vertex);
    api->attach_shader(program, fragment);
    api->link_program(program);

    int status = 0;

    api->get_program_iv(program, MANO_GL_LINK_STATUS, &status);
    api->delete_shader(vertex);
    api->delete_shader(fragment);

    if (status == 0) {
        char log[1024] = {0};
        int info_length = 0;

        api->get_program_info_log(program, (int)sizeof(log), &info_length, log);

        mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                              mano_i18n_embedded_key_logGlProgramLinkFailed,
                              log);

        api->delete_program(program);
        return 0U;
    }

    return program;
}

#else

// OpenGL is only compiled on the platforms that draw with it; the declaration
// keeps this translation unit non-empty on Windows.
extern int mano_gl_api_stub;

#endif
