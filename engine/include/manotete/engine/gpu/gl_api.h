#ifndef MANOTETE_ENGINE_GPU_GL_API_H
#define MANOTETE_ENGINE_GPU_GL_API_H

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace manotete::engine::gpu::gl {
/** Constants and entry points of the OpenGL backend, shared by desktop GL and
    GLES. */
inline constexpr std::uint32_t false_value = 0u;

inline constexpr std::uint32_t true_value = 1u;
inline constexpr std::uint32_t no_error = 0u;
inline constexpr std::uint32_t triangles = 0x0004u;
inline constexpr std::uint32_t blend = 0x0BE2u;
inline constexpr std::uint32_t one = 1u;
inline constexpr std::uint32_t one_minus_src_alpha = 0x0303u;
inline constexpr std::uint32_t color_buffer_bit = 0x00004000u;
inline constexpr std::uint32_t unsigned_byte = 0x1401u;
inline constexpr std::uint32_t unsigned_int = 0x1405u;
inline constexpr std::uint32_t float_type = 0x1406u;
inline constexpr std::uint32_t red = 0x1903u;
inline constexpr std::uint32_t rgba = 0x1908u;
inline constexpr std::uint32_t rgba8 = 0x8058u;
inline constexpr std::uint32_t r8 = 0x8229u;
inline constexpr std::uint32_t texture_2d = 0x0DE1u;
inline constexpr std::uint32_t texture0 = 0x84C0u;
inline constexpr std::uint32_t texture1 = 0x84C1u;
inline constexpr std::uint32_t texture_mag_filter = 0x2800u;
inline constexpr std::uint32_t texture_min_filter = 0x2801u;
inline constexpr std::uint32_t texture_wrap_s = 0x2802u;
inline constexpr std::uint32_t texture_wrap_t = 0x2803u;
inline constexpr std::uint32_t linear = 0x2601u;
inline constexpr std::uint32_t clamp_to_edge = 0x812Fu;
inline constexpr std::uint32_t array_buffer = 0x8892u;
inline constexpr std::uint32_t element_array_buffer = 0x8893u;
inline constexpr std::uint32_t uniform_buffer = 0x8A11u;
inline constexpr std::uint32_t stream_draw = 0x88E0u;
inline constexpr std::uint32_t vertex_shader = 0x8B31u;
inline constexpr std::uint32_t fragment_shader = 0x8B30u;
inline constexpr std::uint32_t compile_status = 0x8B81u;
inline constexpr std::uint32_t link_status = 0x8B82u;
inline constexpr std::uint32_t program_binary_length = 0x8741u;
inline constexpr std::uint32_t num_program_binary_formats = 0x87FEu;
inline constexpr std::uint32_t unpack_alignment = 0x0CF5u;
inline constexpr std::uint32_t unpack_row_length = 0x0CF2u;
inline constexpr std::uint32_t pack_alignment = 0x0D05u;
inline constexpr std::uint32_t max_texture_size = 0x0D33u;
inline constexpr std::uint32_t version = 0x1F02u;
inline constexpr std::uint32_t renderer_name = 0x1F01u;
inline constexpr std::uint32_t framebuffer = 0x8D40u;
inline constexpr std::uint32_t color_attachment0 = 0x8CE0u;
inline constexpr std::uint32_t framebuffer_complete = 0x8CD5u;

/** One entry per GL function the renderer needs, resolved for the current
    context. */
struct functions {
    void (*clear)(std::uint32_t mask);
    void (*clear_color)(float red, float green, float blue, float alpha);
    void (*viewport)(int x, int y, int width, int height);
    void (*enable)(std::uint32_t capability);

    void (*blend_func)(std::uint32_t source, std::uint32_t destination);
    void (*gen_buffers)(int count, std::uint32_t *buffers);
    void (*delete_buffers)(int count, const std::uint32_t *buffers);
    void (*bind_buffer)(std::uint32_t target, std::uint32_t buffer);

    void (*bind_buffer_base)(std::uint32_t target, std::uint32_t index,
                             std::uint32_t buffer);

    void (*buffer_data)(std::uint32_t target, std::ptrdiff_t size,
                        const void *data, std::uint32_t usage);

    void (*gen_vertex_arrays)(int count, std::uint32_t *arrays);
    void (*bind_vertex_array)(std::uint32_t array);
    void (*delete_vertex_arrays)(int count, const std::uint32_t *arrays);
    void (*gen_textures)(int count, std::uint32_t *textures);
    void (*delete_textures)(int count, const std::uint32_t *textures);
    void (*bind_texture)(std::uint32_t target, std::uint32_t texture);

    void (*tex_parameter_i)(std::uint32_t target, std::uint32_t name,
                            int value);

    void (*tex_image_2d)(std::uint32_t target, int level, int internal_format,
                         int width, int height, int border,
                         std::uint32_t format, std::uint32_t type,
                         const void *pixels);

    void (*tex_sub_image_2d)(std::uint32_t target, int level, int x, int y,
                             int width, int height, std::uint32_t format,
                             std::uint32_t type, const void *pixels);

    void (*active_texture)(std::uint32_t unit);
    void (*pixel_store_i)(std::uint32_t name, int value);
    void (*gen_framebuffers)(int count, std::uint32_t *framebuffers);
    void (*delete_framebuffers)(int count, const std::uint32_t *framebuffers);
    void (*bind_framebuffer)(std::uint32_t target, std::uint32_t framebuffer);

    void (*framebuffer_texture_2d)(std::uint32_t target,
                                   std::uint32_t attachment,
                                   std::uint32_t texture_target,
                                   std::uint32_t texture, int level);

    std::uint32_t (*check_framebuffer_status)(std::uint32_t target);

    void (*read_pixels)(int x, int y, int width, int height,
                        std::uint32_t format, std::uint32_t type, void *pixels);

    std::uint32_t (*create_shader)(std::uint32_t type);

    void (*shader_source)(std::uint32_t shader, int count,
                          const char *const *source, const int *length);

    void (*compile_shader)(std::uint32_t shader);

    void (*get_shader_iv)(std::uint32_t shader, std::uint32_t name,
                          int *parameters);

    void (*get_shader_info_log)(std::uint32_t shader, int max_length,
                                int *length, char *log);

    void (*delete_shader)(std::uint32_t shader);
    std::uint32_t (*create_program)();
    void (*attach_shader)(std::uint32_t program, std::uint32_t shader);
    void (*link_program)(std::uint32_t program);

    void (*get_program_iv)(std::uint32_t program, std::uint32_t name,
                           int *parameters);

    void (*get_program_info_log)(std::uint32_t program, int max_length,
                                 int *length, char *log);

    void (*delete_program)(std::uint32_t program);
    void (*use_program)(std::uint32_t program);

    std::uint32_t (*get_uniform_block_index)(std::uint32_t program,
                                             const char *name);

    void (*uniform_block_binding)(std::uint32_t program, std::uint32_t index,
                                  std::uint32_t binding);

    void (*get_program_binary)(std::uint32_t program, int max_length,
                               int *length, std::uint32_t *binary_format,
                               void *binary);

    void (*program_binary)(std::uint32_t program, std::uint32_t binary_format,
                           const void *binary, int length);

    void (*vertex_attrib_pointer)(std::uint32_t index, int size,
                                  std::uint32_t type, unsigned char normalized,
                                  int stride, const void *pointer);

    void (*enable_vertex_attrib_array)(std::uint32_t index);

    void (*draw_elements)(std::uint32_t mode, int count, std::uint32_t type,
                          const void *indices);

    std::uint32_t (*get_error)();
    void (*get_integerv)(std::uint32_t name, int *parameters);
    const char *(*get_string)(std::uint32_t name);
};

/** Resolves every entry for the current GL context; false when one is
    missing. */
bool load(functions &api);

/** The two shader sources a program is built from, bundled so a swapped vertex
    and fragment pair can never compile into a silently broken program. */
struct shader_sources {
    std::string_view vertex;
    std::string_view fragment;
};

/** Compiles and links the given sources into a program; attribute locations
    and uniform block bindings come from the generated GLSL source. Returns 0
    on failure. */
std::uint32_t program_create(const functions &api,
                             const shader_sources &sources);
} // namespace manotete::engine::gpu::gl

#endif // MANOTETE_ENGINE_GPU_GL_API_H
