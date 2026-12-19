#include "manotete/engine/ui/draw_list.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "manotete/engine/gpu/renderer.h"

namespace manotete::engine::ui {
namespace {
constexpr std::size_t vertex_chunk_limit = 16384;

/// A quad is four vertices and six indices, so holding the index budget to that
/// proportion keeps one chunk's index buffer small next to its vertex window
/// while leaving the whole 32-bit index range available to a single draw.
constexpr std::size_t index_chunk_limit = vertex_chunk_limit / 2U * 3U;

constexpr float shape_margin = 1.0F;

gpu::vertex make_vertex(float x, float y, float u, float v, const color &tint) {
    const float alpha = static_cast<float>(tint.a) / 255.0F;

    auto channel = [alpha](std::uint8_t value) {
        return static_cast<std::uint8_t>(static_cast<float>(value) * alpha);
    };

    return {
        .x = x,
        .y = y,
        .u = u,
        .v = v,
        .rgba = {channel(tint.r), channel(tint.g), channel(tint.b), tint.a},

        .shape = {0.0F, 0.0F, 0.0F, 0.0F},
        .radii = {0.0F, 0.0F, 0.0F, 0.0F},
        .stroke = 0.0F,
    };
}

gpu::vertex make_shape_vertex(float x, float y, float u, float v,
                              const color &tint, const rect &area,
                              const corners &radius, float stroke) {
    gpu::vertex result = make_vertex(x, y, u, v, tint);

    result.shape.at(0) = area.x;
    result.shape.at(1) = area.y;
    result.shape.at(2) = area.right();
    result.shape.at(3) = area.bottom();
    result.radii.at(0) = radius.top_left;
    result.radii.at(1) = radius.top_right;
    result.radii.at(2) = radius.bottom_right;
    result.radii.at(3) = radius.bottom_left;
    result.stroke = stroke;

    return result;
}

corners clamp_corners(const rect &area, const corners &radius) {
    const float limit = std::max(std::min(area.w, area.h) * 0.5F, 0.0F);

    return {
        .top_left = std::clamp(radius.top_left, 0.0F, limit),
        .top_right = std::clamp(radius.top_right, 0.0F, limit),
        .bottom_right = std::clamp(radius.bottom_right, 0.0F, limit),
        .bottom_left = std::clamp(radius.bottom_left, 0.0F, limit),
    };
}

bool rounded(const corners &radius) {
    return radius.top_left >= 0.5F || radius.top_right >= 0.5F ||
           radius.bottom_right >= 0.5F || radius.bottom_left >= 0.5F;
}

/// A quad's texture rectangle; one value keeps the four coordinates out of the
/// same argument group as a texture handle or a scalar.
struct uvs {
    float u0 = 0.0F;
    float v0 = 0.0F;
    float u1 = 0.0F;
    float v1 = 0.0F;
};

constexpr uvs default_uv{};

/// The rectangle of its texture an image covers when cropped into `area`: the
/// whole texture unless the style fills the box and the texture's own ratio
/// differs from it.
uvs image_uvs(const rect &area, const image_style &style, float aspect) {
    uvs result{.u0 = 0.0F, .v0 = 0.0F, .u1 = 1.0F, .v1 = 1.0F};

    if (!style.cover || aspect <= 0.0F || area.w <= 0.0F || area.h <= 0.0F) {
        return result;
    }

    const float box_aspect = area.w / area.h;

    if (box_aspect > aspect) {
        result.v0 = (1.0F - (aspect / box_aspect)) * 0.5F;
        result.v1 = 1.0F - result.v0;
    } else if (box_aspect < aspect) {
        result.u0 = (1.0F - (box_aspect / aspect)) * 0.5F;
        result.u1 = 1.0F - result.u0;
    }

    return result;
}

/// The smallest box holding both sides of a cross-fade, so the single quad the
/// blend draws reaches every pixel either image owns.
rect union_area(const rect &earlier, const rect &later) {
    if (earlier.empty()) {
        return later;
    }

    if (later.empty()) {
        return earlier;
    }

    const float left = std::min(earlier.x, later.x);
    const float top = std::min(earlier.y, later.y);

    return {
        .x = left,
        .y = top,
        .w = std::max(earlier.right(), later.right()) - left,
        .h = std::max(earlier.bottom(), later.bottom()) - top,
    };
}
} // namespace

struct draw_list::impl {
    /// One recorded pixel blend: the two images, the box each fills, the
    /// rectangle of its own texture that box maps onto and the share of the
    /// incoming side. It travels with the batch because the shader reads it
    /// from the uniform block, not from the vertices.
    struct crossfade_pair {
        gpu::texture_id previous = gpu::texture_none;
        gpu::texture_id current = gpu::texture_none;
        rect previous_area;
        rect current_area;
        uvs previous_uv;
        uvs current_uv;
        float mix = 0.0F;
    };

    struct batch {
        rect clip;
        gpu::texture_id texture = gpu::texture_none;

        /// The blend this batch paints, absent for every ordinary batch.
        std::optional<crossfade_pair> blend;

        bool text = false;
        std::size_t first = 0;
        std::size_t count = 0;
    };

    /// One batch's share of a chunk. A batch on its own can exceed the chunk
    /// limits, and only splitting the index stream keeps it drawable.
    struct chunk_part {
        std::size_t batch = 0;
        std::size_t first = 0;
        std::size_t count = 0;
    };

    gpu::texture_id white = gpu::texture_none;
    rect viewport{.x = 0.0F, .y = 0.0F, .w = 1280.0F, .h = 720.0F};
    int pixel_width = 0;
    int pixel_height = 0;
    float vertical_pan = 0.0F;
    bool submitted = false;
    std::vector<gpu::vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<batch> batches;
    std::vector<rect> clips;
    std::vector<chunk_part> parts;

    /// Per-submit cursors that let one batch split across several chunks
    /// without tearing a triangle apart; rebuilt fresh in submit each frame.
    std::size_t batch_index = 0;

    std::size_t cursor = 0;
    std::size_t first_vertex = 0;
    std::size_t last_vertex = 0;
    std::size_t index_total = 0;

    void reset() {
        vertices.clear();
        indices.clear();
        batches.clear();
        clips.clear();
        submitted = false;
    }

    [[nodiscard]] rect current_clip() const {
        return clips.empty() ? viewport : clips.back();
    }

    void record(gpu::texture_id texture, std::size_t first, bool text,
                std::optional<crossfade_pair> blend = std::nullopt) {
        const std::size_t count = indices.size() - first;

        if (count == 0) {
            return;
        }

        const rect clip_area = current_clip();

        // A cross-fade never merges with another batch: its rectangles and
        // weight ride in the uniform block, so one draw can carry only one
        // pair.
        if (!batches.empty() && !batches.back().blend.has_value() &&
            !blend.has_value()) {
            batch &last = batches.back();

            if (last.texture == texture && last.text == text &&
                last.first + last.count == first &&
                last.clip.x == clip_area.x && last.clip.y == clip_area.y &&
                last.clip.w == clip_area.w && last.clip.h == clip_area.h) {
                last.count += count;
                return;
            }
        }

        batches.push_back({
            .clip = clip_area,
            .texture = texture,
            .blend = blend,
            .text = text,
            .first = first,
            .count = count,
        });
    }

    std::uint32_t vertex(float x, float y, float u, float v,
                         const color &tint) {
        vertices.push_back(make_vertex(x, y, u, v, tint));
        return static_cast<std::uint32_t>(vertices.size() - 1);
    }

    std::uint32_t shape_vertex(float x, float y, float u, float v,
                               const color &tint, const rect &area,
                               const corners &radius, float stroke) {
        vertices.push_back(
            make_shape_vertex(x, y, u, v, tint, area, radius, stroke));

        return static_cast<std::uint32_t>(vertices.size() - 1);
    }

    void triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        indices.push_back(a);
        indices.push_back(b);
        indices.push_back(c);
    }

    void quad(const rect &area, const color &tint, gpu::texture_id texture,
              const uvs &uv, bool text = false) {
        const std::size_t first = indices.size();
        const auto a = vertex(area.x, area.y, uv.u0, uv.v0, tint);
        const auto b = vertex(area.right(), area.y, uv.u1, uv.v0, tint);
        const auto c = vertex(area.right(), area.bottom(), uv.u1, uv.v1, tint);
        const auto d = vertex(area.x, area.bottom(), uv.u0, uv.v1, tint);
        triangle(a, b, c);
        triangle(a, c, d);
        record(texture, first, text);
    }

    /// Records the one quad a cross-fade paints. Its vertices carry no uv
    /// because the shader remaps each side from the pixel position, which also
    /// keeps the blend clear of the rounded-box fields the shape path fills.
    void blend_quad(const crossfade_pair &pair, const color &tint) {
        const rect area = union_area(pair.previous_area, pair.current_area);
        const std::size_t first = indices.size();
        const auto a = vertex(area.x, area.y, 0.0F, 0.0F, tint);
        const auto b = vertex(area.right(), area.y, 0.0F, 0.0F, tint);
        const auto c = vertex(area.right(), area.bottom(), 0.0F, 0.0F, tint);
        const auto d = vertex(area.x, area.bottom(), 0.0F, 0.0F, tint);

        triangle(a, b, c);
        triangle(a, c, d);
        record(pair.current, first, false, pair);
    }

    /// One blend's uniforms in device pixels, laid out as the shader's own
    /// tail: each side's box, each side's rectangle inside its own texture,
    /// then the switch and the share of the incoming side.
    [[nodiscard]] static std::array<float, gpu::crossfade_param_count>
    crossfade_params(const crossfade_pair &pair, float scale, float pan,
                     const point &origin) {
        return {
            (pair.previous_area.x + origin.x) * scale,
            (pair.previous_area.y + origin.y - pan) * scale,
            pair.previous_area.w * scale,
            pair.previous_area.h * scale,
            (pair.current_area.x + origin.x) * scale,
            (pair.current_area.y + origin.y - pan) * scale,
            pair.current_area.w * scale,
            pair.current_area.h * scale,
            pair.previous_uv.u0,
            pair.previous_uv.v0,
            pair.previous_uv.u1,
            pair.previous_uv.v1,
            pair.current_uv.u0,
            pair.current_uv.v0,
            pair.current_uv.u1,
            pair.current_uv.v1,
            1.0F,
            pair.mix,
            0.0F,
            0.0F,
        };
    }

    void shape_quad(const rect &area, const color &top, const color &bottom,
                    const corners &radius, gpu::texture_id texture,
                    const uvs &uv, float stroke) {
        const corners clamped = clamp_corners(area, radius);

        const rect box{
            .x = area.x - shape_margin,
            .y = area.y - shape_margin,
            .w = area.w + (shape_margin * 2.0F),
            .h = area.h + (shape_margin * 2.0F),
        };

        auto u_at = [&](float x) {
            const float width = area.w > 0.0F ? area.w : 1.0F;
            return ((x - area.x) / width * (uv.u1 - uv.u0)) + uv.u0;
        };

        auto v_at = [&](float y) {
            const float height = area.h > 0.0F ? area.h : 1.0F;
            return ((y - area.y) / height * (uv.v1 - uv.v0)) + uv.v0;
        };

        const std::size_t first = indices.size();

        const auto a = shape_vertex(box.x, box.y, u_at(box.x), v_at(box.y), top,
                                    area, clamped, stroke);

        const auto b = shape_vertex(box.right(), box.y, u_at(box.right()),
                                    v_at(box.y), top, area, clamped, stroke);

        const auto c =
            shape_vertex(box.right(), box.bottom(), u_at(box.right()),
                         v_at(box.bottom()), bottom, area, clamped, stroke);

        const auto d =
            shape_vertex(box.x, box.bottom(), u_at(box.x), v_at(box.bottom()),
                         bottom, area, clamped, stroke);

        triangle(a, b, c);
        triangle(a, c, d);
        record(texture, first, false);
    }
};

draw_list::draw_list() : impl_(std::make_unique<impl>()) {}

draw_list::~draw_list() = default;

draw_list::draw_list(draw_list &&list) noexcept = default;

draw_list &draw_list::operator=(draw_list &&list) noexcept = default;

void draw_list::begin(gpu::texture_id white) {
    impl_->reset();
    impl_->white = white;
    impl_->vertical_pan = 0.0F;
}

void draw_list::set_viewport(const rect &viewport, const pixel_extent &pixels) {
    impl_->viewport = viewport;
    impl_->pixel_width = pixels.width;
    impl_->pixel_height = pixels.height;
}

void draw_list::set_vertical_pan(float offset) {
    impl_->vertical_pan = std::max(offset, 0.0F);
}

rect draw_list::clip() const { return impl_->current_clip(); }

void draw_list::push_clip(const rect &area) {
    impl_->clips.push_back(impl_->current_clip().intersect(area));
}

void draw_list::pop_clip() {
    if (!impl_->clips.empty()) {
        impl_->clips.pop_back();
    }
}

void draw_list::fill(const rect &area, const color &tint) {
    if (area.empty() || tint.a == 0) {
        return;
    }

    impl_->quad(area, tint, impl_->white, {});
}

void draw_list::fill_rounded(const rect &area, const color &tint,
                             const corners &radius) {
    if (area.empty() || tint.a == 0) {
        return;
    }

    impl_->shape_quad(area, tint, tint, radius, impl_->white, default_uv, 0.0F);
}

void draw_list::fill_gradient(const rect &area, const color &top,
                              const color &bottom, const corners &radius) {
    if (area.empty() || (top.a == 0 && bottom.a == 0)) {
        return;
    }

    impl_->shape_quad(area, top, bottom, radius, impl_->white, default_uv,
                      0.0F);
}

void draw_list::stroke(const rect &area, const color &tint,
                       const corners &radius, float thickness) {
    if (area.empty() || tint.a == 0 || thickness <= 0.0F) {
        return;
    }

    impl_->shape_quad(area, tint, tint, radius, impl_->white, default_uv,
                      thickness);
}

void draw_list::image(gpu::texture_id texture, const rect &area,
                      const image_style &style, float aspect) {
    if (area.empty() || style.tint.a == 0 || texture == gpu::texture_none) {
        return;
    }

    const uvs uv = image_uvs(area, style, aspect);

    if (!rounded(style.radius)) {
        impl_->quad(area, style.tint, texture, uv);
        return;
    }

    impl_->shape_quad(area, style.tint, style.tint, style.radius, texture, uv,
                      0.0F);
}

void draw_list::crossfade(const image_face &previous, const image_face &current,
                          const image_style &style, float t) {
    if (style.tint.a == 0) {
        return;
    }

    const bool has_previous =
        previous.texture != gpu::texture_none && !previous.area.empty();

    const bool has_current =
        current.texture != gpu::texture_none && !current.area.empty();

    // A side that never reached VRAM contributes nothing to a per-pixel blend,
    // which would leave a hole shaped exactly like it, so the image that is
    // ready is painted alone; the same holds at either end of the blend, where
    // one side already owns every pixel and the other would only feather its
    // edge.
    if (!has_previous || !has_current || t <= 0.0F || t >= 1.0F) {
        const bool take_current = has_current && (!has_previous || t >= 1.0F);

        const image_face &ready = take_current ? current : previous;

        if (ready.texture != gpu::texture_none && !ready.area.empty()) {
            image(ready.texture, ready.area, style, ready.aspect);
        }

        return;
    }

    impl_->blend_quad(
        {
            .previous = previous.texture,
            .current = current.texture,
            .previous_area = previous.area,
            .current_area = current.area,
            .previous_uv = image_uvs(previous.area, style, previous.aspect),
            .current_uv = image_uvs(current.area, style, current.aspect),
            .mix = t,
        },
        style.tint);
}

void draw_list::glyph(gpu::texture_id texture, const rect &area, float u0,
                      float v0, float u1, float v1, const color &tint) {
    if (area.empty() || tint.a == 0 || texture == gpu::texture_none) {
        return;
    }

    impl_->quad(area, tint, texture, {.u0 = u0, .v0 = v0, .u1 = u1, .v1 = v1},
                true);
}

bool draw_list::empty() const { return impl_->batches.empty(); }

void draw_list::submit(gpu::renderer &gpu, float scale) {
    impl &state = *impl_;

    // The recorded dp vertices are converted in place, so drawing the same
    // frame twice would scale and pan them twice.
    if (state.submitted) {
        return;
    }

    state.submitted = true;

    if (state.batches.empty() || state.pixel_width <= 0 ||
        state.pixel_height <= 0) {
        return;
    }

    const float pan = state.vertical_pan;

    // The viewport's own top-left is the window's first pixel, so a frame that
    // starts its layout inside the protected edges still paints them.
    const point origin = {.x = -state.viewport.x, .y = -state.viewport.y};

    scale_recorded_vertices(scale, pan, origin);

    gpu.draw_ui_pipeline(gpu::pipeline::Ui, {
                                                .width = state.pixel_width,
                                                .height = state.pixel_height,
                                            });

    state.batch_index = 0;
    state.cursor = state.batches.front().first;

    while (state.batch_index < state.batches.size()) {
        gather_chunk();

        if (state.parts.empty()) {
            break;
        }

        if (!upload_chunk(gpu)) {
            return;
        }

        draw_chunk_parts(gpu, scale, pan, origin);
    }
}

void draw_list::scale_recorded_vertices(float scale, float pan,
                                        const point &origin) {
    for (gpu::vertex &target : impl_->vertices) {
        target.x = (target.x + origin.x) * scale;
        target.y = (target.y + origin.y - pan) * scale;
        target.shape.at(0) = (target.shape.at(0) + origin.x) * scale;
        target.shape.at(1) = (target.shape.at(1) + origin.y - pan) * scale;
        target.shape.at(2) = (target.shape.at(2) + origin.x) * scale;
        target.shape.at(3) = (target.shape.at(3) + origin.y - pan) * scale;

        for (float &corner : target.radii) {
            corner *= scale;
        }

        target.stroke *= scale;
    }
}

void draw_list::gather_chunk() {
    impl &state = *impl_;

    state.first_vertex = static_cast<std::size_t>(-1);
    state.last_vertex = 0;
    state.index_total = 0;

    state.parts.clear();

    while (state.batch_index < state.batches.size() &&
           state.index_total < index_chunk_limit) {
        const impl::batch &batch = state.batches.at(state.batch_index);
        const std::size_t end = batch.first + batch.count;
        const std::size_t begin = state.cursor;
        std::size_t stop = begin;

        // Indices are added in whole triangles, so a chunk may end in the
        // middle of a batch without tearing one apart.
        while (stop < end) {
            const std::size_t next = std::min(end, stop + 3);

            if (state.index_total + (next - stop) > index_chunk_limit) {
                break;
            }

            auto low = static_cast<std::size_t>(-1);
            std::size_t high = 0;

            for (std::size_t item = stop; item < next; ++item) {
                const std::size_t used = state.indices.at(item);
                low = std::min(low, used);
                high = std::max(high, used);
            }

            const std::size_t span_first = std::min(state.first_vertex, low);
            const std::size_t span_last = std::max(state.last_vertex, high + 1);

            if (state.index_total > 0 &&
                span_last - span_first > vertex_chunk_limit) {
                break;
            }

            state.first_vertex = span_first;
            state.last_vertex = span_last;
            state.index_total += next - stop;
            stop = next;
        }

        if (stop > begin) {
            state.parts.push_back({
                .batch = state.batch_index,
                .first = begin,
                .count = stop - begin,
            });
        }

        state.cursor = stop;

        if (stop < end) {
            break;
        }

        ++state.batch_index;

        if (state.batch_index < state.batches.size()) {
            state.cursor = state.batches.at(state.batch_index).first;
        }
    }
}

bool draw_list::upload_chunk(gpu::renderer &gpu) {
    impl &state = *impl_;

    const std::size_t vertex_count = state.last_vertex - state.first_vertex;

    // Every part of the chunk sits on one contiguous run of `indices`, so the
    // rebasing can happen in place; those entries are never read as absolute
    // values again, and later chunks own the untouched tail.
    const std::size_t first = state.parts.front().first;
    const std::size_t index_total = state.index_total;
    const std::size_t first_vertex = state.first_vertex;

    const auto begin =
        state.indices.begin() + static_cast<std::ptrdiff_t>(first);

    const auto stop = begin + static_cast<std::ptrdiff_t>(index_total);

    for (auto cursor = begin; cursor != stop; ++cursor) {
        *cursor = static_cast<std::uint32_t>(static_cast<std::size_t>(*cursor) -
                                             first_vertex);
    }

    const std::span<const gpu::vertex> vertices{state.vertices};
    const std::span<const std::uint32_t> indices{state.indices};

    return gpu.draw_ui_upload(vertices.subspan(state.first_vertex).data(),
                              vertex_count * sizeof(gpu::vertex),
                              indices.subspan(first, index_total).data(),
                              index_total * sizeof(std::uint32_t));
}

void draw_list::draw_chunk_parts(gpu::renderer &gpu, float scale, float pan,
                                 const point &origin) {
    impl &state = *impl_;
    std::size_t offset = 0;

    const auto pixel_width = static_cast<float>(state.pixel_width);
    const auto pixel_height = static_cast<float>(state.pixel_height);

    for (const impl::chunk_part &part : state.parts) {
        const impl::batch &batch = state.batches.at(part.batch);

        const float left = std::clamp(
            std::floor((batch.clip.x + origin.x) * scale), 0.0F, pixel_width);

        const float right =
            std::clamp(std::ceil((batch.clip.right() + origin.x) * scale), 0.0F,
                       pixel_width);

        const float top =
            std::clamp(std::floor((batch.clip.y + origin.y - pan) * scale),
                       0.0F, pixel_height);

        const float bottom = std::clamp(
            std::ceil((batch.clip.bottom() + origin.y - pan) * scale), 0.0F,
            pixel_height);

        // A pan can push a batch completely outside the window, where a
        // scissor rectangle with negative size is invalid on the backends.
        if (right > left && bottom > top) {
            const std::array<float, 4> clip = {
                left,
                top,
                right - left,
                bottom - top,
            };

            gpu.draw_ui_text_mode(batch.text);
            gpu.draw_ui_clip(clip);

            // Every batch states what it blends, so a plain batch after a
            // cross-fade cannot inherit its rectangles or its weight.
            if (batch.blend.has_value()) {
                const std::array<float, gpu::crossfade_param_count> params =
                    impl::crossfade_params(*batch.blend, scale, pan, origin);

                gpu.draw_ui_crossfade(batch.blend->previous, params);
            } else {
                gpu.draw_ui_crossfade(gpu::texture_none, {});
            }

            if (batch.texture != gpu::texture_none) {
                gpu.draw_ui_texture(batch.texture);
            }

            gpu.draw_ui_triangles(offset,
                                  static_cast<std::uint32_t>(part.count));
        }

        offset += part.count;
    }
}
} // namespace manotete::engine::ui
