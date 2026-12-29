#ifndef MANO_ENGINE_GPU_GL_API_TYPES_H
#define MANO_ENGINE_GPU_GL_API_TYPES_H

#if !defined(_WIN32)

#include <stddef.h>
#include <stdint.h>

/// One entry per GL function the renderer needs, resolved for the current
/// context. The table is a plain aggregate: the loader fills it once and every
/// other GL translation unit only calls through it.
typedef struct mano_gl_api {
    void (*clear)(uint32_t mask);
    void (*clear_color)(float red, float green, float blue, float alpha);
    void (*viewport)(int x, int y, int width, int height);
    void (*enable)(uint32_t capability);

    void (*blend_func)(uint32_t source, uint32_t destination);
    void (*gen_buffers)(int count, uint32_t *buffers);
    void (*delete_buffers)(int count, const uint32_t *buffers);
    void (*bind_buffer)(uint32_t target, uint32_t buffer);

    void (*bind_buffer_base)(uint32_t target, uint32_t index, uint32_t buffer);

    void (*buffer_data)(uint32_t target, ptrdiff_t size, const void *data,
                        uint32_t usage);

    void (*gen_vertex_arrays)(int count, uint32_t *arrays);
    void (*bind_vertex_array)(uint32_t array);
    void (*delete_vertex_arrays)(int count, const uint32_t *arrays);
    void (*gen_textures)(int count, uint32_t *textures);
    void (*delete_textures)(int count, const uint32_t *textures);
    void (*bind_texture)(uint32_t target, uint32_t texture);

    void (*tex_parameter_i)(uint32_t target, uint32_t name, int value);

    void (*tex_image_2d)(uint32_t target, int level, int internal_format,
                         int width, int height, int border, uint32_t format,
                         uint32_t type, const void *pixels);

    void (*tex_sub_image_2d)(uint32_t target, int level, int x, int y,
                             int width, int height, uint32_t format,
                             uint32_t type, const void *pixels);

    void (*active_texture)(uint32_t unit);
    void (*pixel_store_i)(uint32_t name, int value);
    void (*gen_framebuffers)(int count, uint32_t *framebuffers);
    void (*delete_framebuffers)(int count, const uint32_t *framebuffers);
    void (*bind_framebuffer)(uint32_t target, uint32_t framebuffer);

    void (*framebuffer_texture_2d)(uint32_t target, uint32_t attachment,
                                   uint32_t texture_target, uint32_t texture,
                                   int level);

    uint32_t (*check_framebuffer_status)(uint32_t target);

    void (*read_pixels)(int x, int y, int width, int height, uint32_t format,
                        uint32_t type, void *pixels);

    uint32_t (*create_shader)(uint32_t type);

    void (*shader_source)(uint32_t shader, int count, const char *const *source,
                          const int *length);

    void (*compile_shader)(uint32_t shader);

    void (*get_shader_iv)(uint32_t shader, uint32_t name, int *parameters);

    void (*get_shader_info_log)(uint32_t shader, int max_length, int *length,
                                char *log);

    void (*delete_shader)(uint32_t shader);
    uint32_t (*create_program)(void);
    void (*attach_shader)(uint32_t program, uint32_t shader);
    void (*link_program)(uint32_t program);

    void (*get_program_iv)(uint32_t program, uint32_t name, int *parameters);

    void (*get_program_info_log)(uint32_t program, int max_length, int *length,
                                 char *log);

    void (*delete_program)(uint32_t program);
    void (*use_program)(uint32_t program);

    uint32_t (*get_uniform_block_index)(uint32_t program, const char *name);

    void (*uniform_block_binding)(uint32_t program, uint32_t index,
                                  uint32_t binding);

    void (*get_program_binary)(uint32_t program, int max_length, int *length,
                               uint32_t *binary_format, void *binary);

    void (*program_binary)(uint32_t program, uint32_t binary_format,
                           const void *binary, int length);

    void (*vertex_attrib_pointer)(uint32_t index, int size, uint32_t type,
                                  unsigned char normalized, int stride,
                                  const void *pointer);

    void (*enable_vertex_attrib_array)(uint32_t index);

    void (*draw_elements)(uint32_t mode, int count, uint32_t type,
                          const void *indices);

    uint32_t (*get_error)(void);
    void (*get_integerv)(uint32_t name, int *parameters);
    const char *(*get_string)(uint32_t name);
} mano_gl_api_t;

/// The two shader sources a program is built from, bundled so a swapped vertex
/// and fragment pair can never compile into a silently broken program. Both
/// texts are borrowed for the call only and need not be NUL-terminated.
typedef struct mano_gl_shader_sources {
    const char *vertex_text;
    size_t vertex_size;
    const char *fragment_text;
    size_t fragment_size;
} mano_gl_shader_sources_t;

#endif // defined(!_WIN32)

#endif // MANO_ENGINE_GPU_GL_API_TYPES_H
