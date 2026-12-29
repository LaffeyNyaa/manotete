#ifndef MANO_ENGINE_GPU_RENDERER_TYPES_H
#define MANO_ENGINE_GPU_RENDERER_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

/// A renderer-side texture id; `MANO_TEXTURE_NONE` means no
/// texture.
typedef uint32_t mano_texture_id_t;

/// Pixel layout of a sampled texture: premultiplied color, or the single
/// coverage channel a glyph distance field is stored in.
typedef enum mano_texture_format {
    MANO_TEXTURE_FORMAT_RGBA8 = 0,
    MANO_TEXTURE_FORMAT_R8,
} mano_texture_format_t;

/// Pipelines shared by the UI layers; the backend resolves each to shaders.
typedef enum mano_pipeline {
    MANO_PIPELINE_NONE = 0,
    MANO_PIPELINE_UI,
} mano_pipeline_t;

#define MANO_TEXTURE_NONE ((mano_texture_id_t)0U)

#define MANO_MAX_TEXTURE_BYTES (256ULL * 1024ULL * 1024ULL)

/// The number of floats in the cross-fade tail of the ui shader's fragment
/// block: each side's box and its rectangle inside its own texture, four floats
/// apiece, then the flag that switches the blend on followed by the share of
/// the incoming side and the two spare slots of that vec4.
#define MANO_CROSSFADE_PARAM_COUNT 20U

/// The sampled slot a cross-fade binds its outgoing image to; the ui shader
/// declares its second sampler at the same binding.
#define MANO_CROSSFADE_SLOT 2U

/// One interface vertex. The shape fields carry the rounded rectangle a pixel
/// is masked against; they stay zero for text and for plain quads.
typedef struct mano_vertex {
    float x;
    float y;
    float u;
    float v;
    uint8_t rgba[4];
    float shape[4];
    float radii[4];
    float stroke;
} mano_vertex_t;

_Static_assert(sizeof(mano_vertex_t) == 56U,
               "the UI vertex layout must stay 56 bytes");

/// A framebuffer's size in device pixels; packed because two bare adjacent
/// ints invite a caller to hand the width where the height belongs.
typedef struct mano_pixel_size {
    int width;
    int height;
} mano_pixel_size_t;

/// What a renderer is created with: the window it draws into, whether a
/// present waits for vertical sync, and whether the shader cache directory is
/// cleared before the backend opens it.
typedef struct mano_renderer_config {
    SDL_Window *window;
    bool vsync;
    bool clear_shader_cache;
} mano_renderer_config_t;

/// The sub-rectangle of a texture an update writes its tightly packed pixels
/// into.
typedef struct mano_texture_rect {
    int x;
    int y;
    uint32_t width;
    uint32_t height;
} mano_texture_rect_t;

/// One shader warm-up pass: the steps done and the steps the pass holds.
typedef struct mano_shader_cache_status {
    uint32_t step;
    uint32_t total;
} mano_shader_cache_status_t;

#endif // MANO_ENGINE_GPU_RENDERER_TYPES_H
