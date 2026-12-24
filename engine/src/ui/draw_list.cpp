#include "manotete/engine/ui/draw_list.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list_state.h"

namespace manotete::engine::ui {
using namespace draw_detail;

void draw_list_state::reset_draw_list() {
    auto &state = *this;
    state.vertices.clear();
    state.indices.clear();
    state.batches.clear();
    state.clips.clear();
    state.submitted = false;
}

rect draw_list_state::current_clip() const {
    return clips.empty() ? viewport : clips.back();
}

namespace {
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

void draw_list_state::record_batch(gpu::texture_id texture, std::size_t first,
                                   bool text,
                                   std::optional<crossfade_pair> blend) {
    auto &state = *this;
    const std::size_t count = state.indices.size() - first;

    if (count == 0) {
        return;
    }

    const rect clip_area = state.current_clip();

    // A cross-fade never merges with another batch: its rectangles and
    // weight ride in the uniform block, so one draw can carry only one
    // pair.
    if (!state.batches.empty() && !state.batches.back().blend.has_value() &&
        !blend.has_value()) {
        batch &last = state.batches.back();

        if (last.texture == texture && last.text == text &&
            last.first + last.count == first && last.clip.x == clip_area.x &&
            last.clip.y == clip_area.y && last.clip.w == clip_area.w &&
            last.clip.h == clip_area.h) {
            last.count += count;
            return;
        }
    }

    state.batches.push_back({
        .clip = clip_area,
        .texture = texture,
        .blend = blend,
        .text = text,
        .first = first,
        .count = count,
    });
}

std::uint32_t draw_list_state::push_vertex(float x, float y, float u, float v,
                                           const color &tint) {
    auto &state = *this;
    state.vertices.push_back(make_vertex(x, y, u, v, tint));
    return static_cast<std::uint32_t>(state.vertices.size() - 1);
}

std::uint32_t draw_list_state::push_shape_vertex(float x, float y, float u,
                                                 float v, const color &tint,
                                                 const rect &area,
                                                 const corners &radius,
                                                 float stroke) {
    auto &state = *this;

    state.vertices.push_back(
        make_shape_vertex(x, y, u, v, tint, area, radius, stroke));

    return static_cast<std::uint32_t>(state.vertices.size() - 1);
}

void draw_list_state::push_triangle(std::uint32_t a, std::uint32_t b,
                                    std::uint32_t c) {
    auto &state = *this;
    state.indices.push_back(a);
    state.indices.push_back(b);
    state.indices.push_back(c);
}

void draw_list_state::push_quad(const rect &area, const color &tint,
                                gpu::texture_id texture, const uvs &uv,
                                bool text) {
    auto &state = *this;
    const std::size_t first = state.indices.size();
    const auto a = state.push_vertex(area.x, area.y, uv.u0, uv.v0, tint);
    const auto b = state.push_vertex(area.right(), area.y, uv.u1, uv.v0, tint);

    const auto c =
        state.push_vertex(area.right(), area.bottom(), uv.u1, uv.v1, tint);

    const auto d = state.push_vertex(area.x, area.bottom(), uv.u0, uv.v1, tint);

    state.push_triangle(a, b, c);
    state.push_triangle(a, c, d);
    state.record_batch(texture, first, text);
}

/// Records the one quad a cross-fade paints. Its vertices carry no uv because
/// the shader remaps each side from the pixel position, which also keeps the
/// blend clear of the rounded-box fields the shape path fills.
void draw_list_state::blend_quad(const crossfade_pair &pair,
                                 const color &tint) {
    auto &state = *this;
    const rect area = union_area(pair.previous_area, pair.current_area);
    const std::size_t first = state.indices.size();
    const auto a = state.push_vertex(area.x, area.y, 0.0F, 0.0F, tint);
    const auto b = state.push_vertex(area.right(), area.y, 0.0F, 0.0F, tint);

    const auto c =
        state.push_vertex(area.right(), area.bottom(), 0.0F, 0.0F, tint);

    const auto d = state.push_vertex(area.x, area.bottom(), 0.0F, 0.0F, tint);

    state.push_triangle(a, b, c);
    state.push_triangle(a, c, d);
    state.record_batch(pair.current, first, false, pair);
}

void draw_list_state::shape_quad(const rect &area, const color &top,
                                 const color &bottom, const corners &radius,
                                 gpu::texture_id texture, const uvs &uv,
                                 float stroke) {
    auto &state = *this;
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

    const std::size_t first = state.indices.size();

    const auto a = state.push_shape_vertex(
        box.x, box.y, u_at(box.x), v_at(box.y), top, area, clamped, stroke);

    const auto b =
        state.push_shape_vertex(box.right(), box.y, u_at(box.right()),
                                v_at(box.y), top, area, clamped, stroke);

    const auto c = state.push_shape_vertex(
        box.right(), box.bottom(), u_at(box.right()), v_at(box.bottom()),
        bottom, area, clamped, stroke);

    const auto d = state.push_shape_vertex(box.x, box.bottom(), u_at(box.x),
                                           v_at(box.bottom()), bottom, area,
                                           clamped, stroke);

    state.push_triangle(a, b, c);
    state.push_triangle(a, c, d);
    state.record_batch(texture, first, false);
}

struct draw_list::impl : draw_list_state {};

draw_list::draw_list() : impl_(std::make_unique<impl>()) {}

draw_list::~draw_list() = default;

draw_list::draw_list(draw_list &&list) noexcept = default;

draw_list &draw_list::operator=(draw_list &&list) noexcept = default;

void draw_list::begin(gpu::texture_id white) {
    impl_->reset_draw_list();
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

    impl_->push_quad(area, tint, impl_->white, {});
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
        impl_->push_quad(area, style.tint, texture, uv);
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

    impl_->push_quad(area, tint, texture,
                     {.u0 = u0, .v0 = v0, .u1 = u1, .v1 = v1}, true);
}

bool draw_list::empty() const { return impl_->batches.empty(); }

void draw_list::submit(gpu::renderer &gpu, float scale) {
    draw_list_state &state = *impl_;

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

    state.scale_recorded_vertices(scale, pan);

    gpu.draw_ui_pipeline(gpu::pipeline::Ui, {
                                                .width = state.pixel_width,
                                                .height = state.pixel_height,
                                            });

    state.batch_index = 0;
    state.cursor = state.batches.front().first;

    while (state.batch_index < state.batches.size()) {
        state.gather_chunk();

        if (state.parts.empty()) {
            break;
        }

        if (!state.upload_chunk(gpu)) {
            return;
        }

        draw_list_state::draw_chunk_parts(state, gpu, scale, pan);
    }
}
} // namespace manotete::engine::ui
