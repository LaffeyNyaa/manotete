#ifndef MANOTETE_ENGINE_GPU_RENDERER_TYPES_H
#define MANOTETE_ENGINE_GPU_RENDERER_TYPES_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace manotete::engine::gpu {
using texture_id = std::uint32_t;

/// Pixel layout of a sampled texture: premultiplied color, or the single
/// coverage channel a glyph distance field is stored in.
enum class texture_format : std::uint8_t { Rgba8, R8 };

/// Pipelines shared by the UI layers; the backend resolves each to shaders.
enum class pipeline : std::uint8_t {
    None,
    Ui,
};

inline constexpr texture_id texture_none = 0;
inline constexpr std::uint64_t max_texture_bytes = 256ULL * 1024ULL * 1024ULL;

/// The tail of the ui shader's fragment block, as that block lays it out in
/// memory: each side's box and its rectangle inside its own texture, four
/// floats apiece, then the flag that switches the blend on followed by the
/// share of the incoming side and the two spare slots of that vec4.
inline constexpr std::size_t crossfade_param_count = 20;

/// The sampled slot a cross-fade binds its outgoing image to; the ui shader
/// declares its second sampler at the same binding.
inline constexpr std::uint32_t crossfade_slot = 2;

/// One interface vertex. The shape fields carry the rounded rectangle a pixel
/// is masked against; they stay zero for text and for plain quads.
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

/// A framebuffer's size in device pixels; packed because two bare adjacent
/// ints invite a caller to hand the width where the height belongs.
struct pixel_size {
    int width = 0;
    int height = 0;
};

/// The sub-rectangle of a texture an update writes its tightly packed pixels
/// into.
struct texture_rect {
    int x = 0;
    int y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

/// One shader warm-up pass: the steps done and the steps the pass holds.
struct shader_cache_status {
    std::uint32_t step = 0;
    std::uint32_t total = 0;
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_RENDERER_TYPES_H
