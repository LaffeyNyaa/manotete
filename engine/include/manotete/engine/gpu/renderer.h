#ifndef MANOTETE_ENGINE_GPU_RENDERER_H
#define MANOTETE_ENGINE_GPU_RENDERER_H

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

namespace manotete::engine::gpu {
using texture_id = std::uint32_t;

/** Pixel layout of a sampled texture: premultiplied color, or the single
    coverage channel a glyph distance field is stored in. */
enum class texture_format : std::uint8_t { Rgba8, R8 };

/** Pipelines shared by the UI layers; the backend resolves each to shaders. */
enum class pipeline : std::uint8_t {
    None,
    Ui,
};

inline constexpr texture_id texture_none = 0;
inline constexpr std::uint64_t max_texture_bytes = 256ULL * 1024ULL * 1024ULL;

/** The tail of the ui shader's fragment block, as that block lays it out in
    memory: each side's box and its rectangle inside its own texture, four
   floats apiece, then the flag that switches the blend on followed by the share
   of the incoming side and the two spare slots of that vec4. */
inline constexpr std::size_t crossfade_param_count = 20;

/** The sampled slot a cross-fade binds its outgoing image to; the ui shader
    declares its second sampler at the same binding. */
inline constexpr std::uint32_t crossfade_slot = 2;

/** One interface vertex. The shape fields carry the rounded rectangle a pixel
    is masked against; they stay zero for text and for plain quads. */
struct vertex {
    float x;
    float y;
    float u;
    float v;
    std::array<std::uint8_t, 4> rgba;
    std::array<float, 4> shape;
    std::array<float, 4> radii;
    float stroke;
};

static_assert(sizeof(vertex) == 56, "UI vertex must be 56 bytes");

/** A framebuffer's size in device pixels; packed because two bare adjacent
    ints invite a caller to hand the width where the height belongs. */
struct pixel_size {
    int width = 0;
    int height = 0;
};

/** The sub-rectangle of a texture an update writes its tightly packed pixels
    into. */
struct texture_rect {
    int x = 0;
    int y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

/** One shader warm-up pass: the steps done and the steps the pass holds. */
struct shader_cache_status {
    std::uint32_t step = 0;
    std::uint32_t total = 0;
};

/** Renders the interface through the platform backend (D3D11 or GL). */
class renderer {
  public:
    struct config {
        SDL_Window *window;
        bool vsync;
        bool clear_shader_cache;
    };

    /** Throws std::runtime_error when the backend cannot be initialized. */
    explicit renderer(const config &renderer_config);

    ~renderer();
    renderer(const renderer &) = delete;
    renderer &operator=(const renderer &) = delete;
    renderer(renderer &&) = delete;
    renderer &operator=(renderer &&) = delete;

    [[nodiscard]] SDL_Window *window() const;

    /** Creates a texture from premultiplied RGBA8 pixels, the format used by
        every image the UI draws. */
    texture_id texture_create_rgba8(const std::uint8_t *pixels,
                                    std::uint32_t width, std::uint32_t height);

    /** Creates a single-channel texture, the format the glyph atlas stores its
        distance fields in. */
    texture_id texture_create_r8(const std::uint8_t *pixels,
                                 std::uint32_t width, std::uint32_t height);

    /** Writes single-channel texels into a sub-rectangle of a texture; rows are
        tightly packed and only `width` bytes long. */
    void texture_update_r8(texture_id id, int x, int y, std::uint32_t width,
                           std::uint32_t height, const std::uint8_t *pixels);

    void texture_destroy(texture_id id);

    /** Returns {0, 0} for unknown textures. */
    [[nodiscard]] std::pair<int, int> texture_size(texture_id id) const;

    /** Clears the frame and sets up rendering state. */
    void begin_frame(int pixel_width, int pixel_height);

    /** Sets up render state for an extra UI pass on top of the current frame
        without clearing the screen. */
    void draw_ui_prepare(int pixel_width, int pixel_height);

    /** Allocates the offscreen RGBA8 target video export renders into, at the
        given pixel size. Drawing to the window continues unchanged; only the
        frames bracketed by `capture_frame_begin` and `capture_frame_end` go
        offscreen, because the visible window must keep animating for the whole
        duration of an export. */
    bool capture_begin(int pixel_width, int pixel_height);

    /** Binds and clears the capture target for one offscreen frame; the
        following draws and `draw_ui_prepare` target it until
        `capture_frame_end`. False when no capture target exists. */
    bool capture_frame_begin();

    /** Closes the offscreen frame opened by `capture_frame_begin`, so the
        following frames render to the window again; cheap and safe to call
        repeatedly. */
    void capture_frame_end();

    /** Copies the last captured frame back as tightly packed RGBA8 rows,
        origin at the top-left. */
    bool capture_read(std::vector<std::uint8_t> &pixels, int &width,
                      int &height);

    /** Releases the capture target allocated by `capture_begin`. */
    void capture_end();

    /** Uploads a vertex/index stream for an extra UI pass. */
    bool draw_ui_upload(const void *vertices, std::size_t vertex_bytes,
                        const void *indices, std::size_t index_bytes);

    void draw_ui_pipeline(pipeline kind, int width, int height);

    /** Clip rectangle in device pixels: x, y, width, height. */
    void draw_ui_clip(std::span<const float> clip);

    /** Whether the following geometry samples a distance field as glyph
        coverage instead of a premultiplied color image. */
    void draw_ui_text_mode(bool sdf);

    /** Binds the texture the following draws sample; an id that is no longer
        resolved binds a transparent fallback so nothing is painted with a
        stale texture. UI batches share the one sampled slot. */
    void draw_ui_texture(texture_id id);

    /** Binds the outgoing image of a pixel cross-fade and feeds the blend:
        `params` is the layout `crossfade_param_count` describes. An empty span
        turns the cross-fade path off again, which every ordinary batch asks
       for; an id that is no longer resolved binds the transparent fallback, so
       that side paints nothing. */
    void draw_ui_crossfade(texture_id previous, std::span<const float> params);

    void draw_ui_triangles(std::size_t first_index, std::uint32_t count);

    void present();

    /** Reports whether the compiling-shaders screen should stay up. */
    [[nodiscard]] bool shader_cache_pending() const;

    /** Warms one pipeline per call and stores the shader cache when finished;
        returns false once the screen can close. */
    bool shader_cache_advance();

    /** Warm-up progress counters for the compiling-shaders screen. */
    [[nodiscard]] shader_cache_status shader_cache_progress() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;

    texture_id create_texture(texture_format format, const std::uint8_t *pixels,
                              std::uint32_t width, std::uint32_t height);

    void update_texture(texture_format format, texture_id id,
                        const texture_rect &region, const std::uint8_t *pixels);
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_RENDERER_H
