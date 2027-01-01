#include "manotete/engine/gpu/gl_function_loader.h"

#if !defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/gl_api_types.h"

#include "locales_embedded.h"

static void log_function_missing(const char *name) {
    mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                          mano_i18n_embedded_key_logGlFunctionMissing, name);
}

// SDL returns one generic function pointer for every name; each table slot
// already has the exact signature. The address is copied bytewise into the
// slot because dereferencing the slot through a different function pointer
// type would violate the aliasing rules, while the copy only relies on both
// pointer representations having the same size.
// A missing symbol is logged once and flips `loaded` so `load` reports the
// incomplete table after trying every name.
static void resolve_function(void *slot, size_t slot_size, const char *name,
                             bool *loaded) {
    const SDL_FunctionPointer address = SDL_GL_GetProcAddress(name);

    if (address == NULL || slot_size != sizeof(address)) {
        log_function_missing(name);
        *loaded = false;
        return;
    }

    memcpy(slot, &address, sizeof(address));
}

mano_status_t mano_gl_function_loader_load(mano_gl_api_t *api) {
    if (api == NULL) {
        return MANO_ERR_INVALID;
    }

    bool loaded = true;

#define MANO_GL_RESOLVE(field, name)                                           \
    resolve_function(&api->field, sizeof(api->field), name, &loaded)

    MANO_GL_RESOLVE(clear, "glClear");

    MANO_GL_RESOLVE(clear_color, "glClearColor");
    MANO_GL_RESOLVE(viewport, "glViewport");
    MANO_GL_RESOLVE(enable, "glEnable");
    MANO_GL_RESOLVE(blend_func, "glBlendFunc");
    MANO_GL_RESOLVE(gen_buffers, "glGenBuffers");
    MANO_GL_RESOLVE(delete_buffers, "glDeleteBuffers");
    MANO_GL_RESOLVE(bind_buffer, "glBindBuffer");
    MANO_GL_RESOLVE(bind_buffer_base, "glBindBufferBase");
    MANO_GL_RESOLVE(buffer_data, "glBufferData");
    MANO_GL_RESOLVE(gen_vertex_arrays, "glGenVertexArrays");
    MANO_GL_RESOLVE(bind_vertex_array, "glBindVertexArray");
    MANO_GL_RESOLVE(delete_vertex_arrays, "glDeleteVertexArrays");
    MANO_GL_RESOLVE(gen_textures, "glGenTextures");
    MANO_GL_RESOLVE(delete_textures, "glDeleteTextures");
    MANO_GL_RESOLVE(bind_texture, "glBindTexture");
    MANO_GL_RESOLVE(tex_parameter_i, "glTexParameteri");
    MANO_GL_RESOLVE(tex_image_2d, "glTexImage2D");
    MANO_GL_RESOLVE(tex_sub_image_2d, "glTexSubImage2D");
    MANO_GL_RESOLVE(active_texture, "glActiveTexture");
    MANO_GL_RESOLVE(pixel_store_i, "glPixelStorei");
    MANO_GL_RESOLVE(gen_framebuffers, "glGenFramebuffers");
    MANO_GL_RESOLVE(delete_framebuffers, "glDeleteFramebuffers");
    MANO_GL_RESOLVE(bind_framebuffer, "glBindFramebuffer");
    MANO_GL_RESOLVE(framebuffer_texture_2d, "glFramebufferTexture2D");
    MANO_GL_RESOLVE(check_framebuffer_status, "glCheckFramebufferStatus");
    MANO_GL_RESOLVE(read_pixels, "glReadPixels");
    MANO_GL_RESOLVE(create_shader, "glCreateShader");
    MANO_GL_RESOLVE(shader_source, "glShaderSource");
    MANO_GL_RESOLVE(compile_shader, "glCompileShader");
    MANO_GL_RESOLVE(get_shader_iv, "glGetShaderiv");
    MANO_GL_RESOLVE(get_shader_info_log, "glGetShaderInfoLog");
    MANO_GL_RESOLVE(delete_shader, "glDeleteShader");
    MANO_GL_RESOLVE(create_program, "glCreateProgram");
    MANO_GL_RESOLVE(attach_shader, "glAttachShader");
    MANO_GL_RESOLVE(link_program, "glLinkProgram");
    MANO_GL_RESOLVE(get_program_iv, "glGetProgramiv");
    MANO_GL_RESOLVE(get_program_info_log, "glGetProgramInfoLog");
    MANO_GL_RESOLVE(delete_program, "glDeleteProgram");
    MANO_GL_RESOLVE(use_program, "glUseProgram");
    MANO_GL_RESOLVE(get_uniform_block_index, "glGetUniformBlockIndex");
    MANO_GL_RESOLVE(uniform_block_binding, "glUniformBlockBinding");
    MANO_GL_RESOLVE(get_program_binary, "glGetProgramBinary");
    MANO_GL_RESOLVE(program_binary, "glProgramBinary");
    MANO_GL_RESOLVE(vertex_attrib_pointer, "glVertexAttribPointer");
    MANO_GL_RESOLVE(enable_vertex_attrib_array, "glEnableVertexAttribArray");
    MANO_GL_RESOLVE(draw_elements, "glDrawElements");
    MANO_GL_RESOLVE(get_error, "glGetError");
    MANO_GL_RESOLVE(get_integerv, "glGetIntegerv");
    MANO_GL_RESOLVE(get_string, "glGetString");

#undef MANO_GL_RESOLVE

    return loaded ? MANO_OK : MANO_ERR_STATE;
}

#else

extern int mano_gl_function_loader_stub;

#endif
