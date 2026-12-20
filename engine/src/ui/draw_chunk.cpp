#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/draw_list_state.h"

namespace manotete::engine::ui::draw_detail {
namespace {
constexpr std::size_t vertex_chunk_limit = 16384;

/// A quad is four vertices and six indices, so holding the index budget to that
/// proportion keeps one chunk's index buffer small next to its vertex window
/// while leaving the whole 32-bit index range available to a single draw.
constexpr std::size_t index_chunk_limit = vertex_chunk_limit / 2U * 3U;

/// One blend's uniforms in device pixels, laid out as the shader's own tail:
/// each side's box, each side's rectangle inside its own texture, then the
/// switch and the share of the incoming side.
std::array<float, gpu::crossfade_param_count>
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
} // namespace

void scale_recorded_vertices(draw_list_state &state, float scale, float pan,
                             const point &origin) {
    for (gpu::vertex &target : state.vertices) {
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

void gather_chunk(draw_list_state &state) {
    state.first_vertex = static_cast<std::size_t>(-1);
    state.last_vertex = 0;
    state.index_total = 0;

    state.parts.clear();

    while (state.batch_index < state.batches.size() &&
           state.index_total < index_chunk_limit) {
        const batch &current = state.batches.at(state.batch_index);
        const std::size_t end = current.first + current.count;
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

bool upload_chunk(draw_list_state &state, gpu::renderer &gpu) {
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

void draw_chunk_parts(const draw_list_state &state, gpu::renderer &gpu,
                      float scale, float pan, const point &origin) {
    std::size_t offset = 0;

    const auto pixel_width = static_cast<float>(state.pixel_width);
    const auto pixel_height = static_cast<float>(state.pixel_height);

    for (const chunk_part &part : state.parts) {
        const batch &current = state.batches.at(part.batch);

        const float left = std::clamp(
            std::floor((current.clip.x + origin.x) * scale), 0.0F, pixel_width);

        const float right =
            std::clamp(std::ceil((current.clip.right() + origin.x) * scale),
                       0.0F, pixel_width);

        const float top =
            std::clamp(std::floor((current.clip.y + origin.y - pan) * scale),
                       0.0F, pixel_height);

        const float bottom = std::clamp(
            std::ceil((current.clip.bottom() + origin.y - pan) * scale), 0.0F,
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

            gpu.draw_ui_text_mode(current.text);
            gpu.draw_ui_clip(clip);

            // Every batch states what it blends, so a plain batch after a
            // cross-fade cannot inherit its rectangles or its weight.
            if (current.blend.has_value()) {
                const std::array<float, gpu::crossfade_param_count> params =
                    crossfade_params(*current.blend, scale, pan, origin);

                gpu.draw_ui_crossfade(current.blend->previous, params);
            } else {
                gpu.draw_ui_crossfade(gpu::texture_none, {});
            }

            if (current.texture != gpu::texture_none) {
                gpu.draw_ui_texture(current.texture);
            }

            gpu.draw_ui_triangles(offset,
                                  static_cast<std::uint32_t>(part.count));
        }

        offset += part.count;
    }
}
} // namespace manotete::engine::ui::draw_detail
