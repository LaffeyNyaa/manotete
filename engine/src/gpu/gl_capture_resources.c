#include "manotete/engine/gpu/gl_capture_resources.h"

#if !defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_api_types.h"

#include "locales_embedded.h"

static void log_create_failed(int pixel_width, int pixel_height) {
    mano_log_message_args(
        MANO_LOG_LEVEL_ERROR, mano_i18n_embedded_key_logTextureCreateNull,
        (unsigned int)pixel_width, (unsigned int)pixel_height);
}

static void log_upload_failed(int pixel_width, int pixel_height,
                              uint32_t error) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                          mano_i18n_embedded_key_logGlTextureUploadFailed,
                          (unsigned int)pixel_width, (unsigned int)pixel_height,
                          (unsigned int)error);
}

void mano_gl_capture_resources_log_create_failed(int pixel_width,
                                                 int pixel_height) {
    log_create_failed(pixel_width, pixel_height);
}

mano_status_t mano_gl_capture_resources_create_texture(const mano_gl_api_t *api,
                                                       int pixel_width,
                                                       int pixel_height,
                                                       uint32_t *texture) {
    if (api == NULL || texture == NULL) {
        return MANO_ERR_INVALID;
    }

    uint32_t created = 0U;

    api->gen_textures(1, &created);

    if (created == 0U) {
        log_create_failed(pixel_width, pixel_height);
        return MANO_ERR_STATE;
    }

    api->bind_texture(MANO_GL_TEXTURE_2D, created);
    api->pixel_store_i(MANO_GL_UNPACK_ALIGNMENT, 1);

    api->tex_parameter_i(MANO_GL_TEXTURE_2D, MANO_GL_TEXTURE_MIN_FILTER,
                         MANO_GL_LINEAR);

    api->tex_parameter_i(MANO_GL_TEXTURE_2D, MANO_GL_TEXTURE_MAG_FILTER,
                         MANO_GL_LINEAR);

    api->tex_image_2d(MANO_GL_TEXTURE_2D, 0, (int)MANO_GL_RGBA8, pixel_width,
                      pixel_height, 0, MANO_GL_RGBA, MANO_GL_UNSIGNED_BYTE,
                      NULL);

    const uint32_t error = api->get_error();

    api->bind_texture(MANO_GL_TEXTURE_2D, 0U);

    if (error == MANO_GL_NO_ERROR) {
        *texture = created;
        return MANO_OK;
    }

    // The out parameter stays untouched on failure, so the texture generated
    // above would leak unless it is deleted here.
    api->delete_textures(1, &created);
    log_upload_failed(pixel_width, pixel_height, error);
    return MANO_ERR_STATE;
}

mano_status_t mano_gl_capture_resources_create_target(const mano_gl_api_t *api,
                                                      uint32_t texture,
                                                      int pixel_width,
                                                      int pixel_height,
                                                      uint32_t *framebuffer) {
    if (api == NULL || framebuffer == NULL) {
        return MANO_ERR_INVALID;
    }

    uint32_t created = 0U;

    api->gen_framebuffers(1, &created);

    if (created == 0U) {
        log_create_failed(pixel_width, pixel_height);
        return MANO_ERR_STATE;
    }

    api->bind_framebuffer(MANO_GL_FRAMEBUFFER, created);

    api->framebuffer_texture_2d(MANO_GL_FRAMEBUFFER, MANO_GL_COLOR_ATTACHMENT0,
                                MANO_GL_TEXTURE_2D, texture, 0);

    const uint32_t status = api->check_framebuffer_status(MANO_GL_FRAMEBUFFER);

    api->bind_framebuffer(MANO_GL_FRAMEBUFFER, 0U);

    if (status == MANO_GL_FRAMEBUFFER_COMPLETE) {
        *framebuffer = created;
        return MANO_OK;
    }

    // As with the texture, the incomplete framebuffer is not handed back, so
    // it is released before reporting the failure.
    api->delete_framebuffers(1, &created);
    log_upload_failed(pixel_width, pixel_height, status);
    return MANO_ERR_STATE;
}

#else

extern int mano_gl_capture_resources_stub;

#endif
