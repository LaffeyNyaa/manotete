#include "manotete/game/ui/map_canvas_draw.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::corners;
using engine::ui::rgb;
using engine::ui::widget_state;

constexpr float pi = std::numbers::pi_v<float>;

constexpr int card_chip_radius = 5;

const color chip_face = rgb(0x0B0B10);
const color link_solid = rgb(0x6F6F7A, 0x99);
const color link_faint = rgb(0x6F6F7A, 0x4D);

bool same_segment(const link_segment &left, const link_segment &right) {
    return left.left == right.left && left.top == right.top &&
           left.width == right.width && left.height == right.height &&
           left.faint == right.faint;
}

/// The yaw arrow direction nearest to `yaw`, as canvas cards cannot rotate.
/// @param yaw Scalar value in yaw, in the units of the surrounding layout.
/// @return Computed count or index.
int yaw_step(float yaw) {
    int step = static_cast<int>(std::lround(yaw * 180.0F / pi / 90.0F)) % 4;

    if (step < 0) {
        step += 4;
    }

    return step;
}

rect canvas_box(const canvas_camera &camera, float x, float y, float width,
                float height) {
    return {
        .x = camera.origin.x + camera.pan_x + (x * camera.ratio),
        .y = camera.origin.y + camera.pan_y + editor::map_top +
             (y * camera.ratio),
        .w = width * camera.ratio,
        .h = height * camera.ratio,
    };
}
} // namespace

std::uint64_t map_canvas_draw::meta_source_hash(core::game &game,
                                                const data::map &map_data) {
    std::uint64_t hash = engine::core::fnv1a(map_data.name);

    hash = engine::core::fnv1a(map_data.thumbnail, hash);

    const auto texture =
        static_cast<std::uint32_t>(game.resolve_texture(map_data.thumbnail));

    hash = engine::core::fnv1a_bytes(&texture, sizeof(texture), {hash});

    for (const data::scene &item : map_data.scenes) {
        hash = engine::core::fnv1a(item.name, hash);

        const auto floor = static_cast<std::uint32_t>(
            std::lround(item.position.at(1) / data::floor_height));

        hash = engine::core::fnv1a_bytes(&floor, sizeof(floor), {hash});
    }

    const auto spawn = static_cast<std::uint32_t>(
        map_data.spawn_scene.value_or(data::no_spawn_scene_value));

    hash = engine::core::fnv1a_bytes(&spawn, sizeof(spawn), {hash});

    return hash;
}

void map_canvas_draw::mark_ghosts(const data::map &map_data, float floor_y,
                                  std::vector<bool> &ghosts) {
    const std::size_t count = map_data.scenes.size();

    ghosts.assign(count, false);

    for (std::size_t index = 0; index < count; ++index) {
        if (!same_floor(map_data.scenes.at(index).position.at(1), floor_y)) {
            continue;
        }

        for (const std::size_t adjacent : map_data.scenes.at(index).adjacent) {
            if (adjacent < count &&
                !same_floor(map_data.scenes.at(adjacent).position.at(1),
                            floor_y)) {
                ghosts.at(adjacent) = true;
            }
        }
    }

    for (std::size_t index = 0; index < count; ++index) {
        if (ghosts.at(index) ||
            same_floor(map_data.scenes.at(index).position.at(1), floor_y)) {
            continue;
        }

        for (const std::size_t adjacent : map_data.scenes.at(index).adjacent) {
            if (adjacent < count &&
                same_floor(map_data.scenes.at(adjacent).position.at(1),
                           floor_y)) {
                ghosts.at(index) = true;
                break;
            }
        }
    }
}

void map_canvas_draw::draw_arrow(frame &frame, const rect &box, int step,
                                 const color &tint) {
    const int rows = std::max(1, static_cast<int>(std::lround(box.h)));
    const float row_height = box.h / static_cast<float>(rows);

    for (int row = 0; row < rows; ++row) {
        const auto position = static_cast<float>(row);
        const float centre = (position + 0.5F) / static_cast<float>(rows);
        const float y = box.y + (position * row_height);

        if (step == 1 || step == 3) {
            const float span =
                box.w * (1.0F - std::abs((centre * 2.0F) - 1.0F));

            const float x = step == 1 ? box.x : box.right() - span;

            frame.surfaces().draw().fill(
                {.x = x, .y = y, .w = span, .h = row_height}, tint);
        } else {
            const float grow = step == 0 ? centre : 1.0F - centre;
            const float span = box.w * grow;

            frame.surfaces().draw().fill(
                {
                    .x = box.x + ((box.w - span) * 0.5F),
                    .y = y,
                    .w = span,
                    .h = row_height,
                },
                tint);
        }
    }
}

void map_canvas_draw::sync_lines(frame &frame, map_state &view,
                                 const std::vector<link_segment> &segments) {
    std::vector<bool> matched(segments.size(), false);

    for (map_state::link_fade &line : view.lines) {
        bool found = false;

        for (std::size_t index = 0; index < segments.size(); ++index) {
            if (matched.at(index) ||
                !same_segment(line.shape, segments.at(index))) {
                continue;
            }

            matched.at(index) = true;
            line.shape = segments.at(index);
            line.value.sync(true);
            found = true;

            break;
        }

        if (!found) {
            line.value.sync(false);
        }

        screen_helpers::advance_fade(frame, line.value);
    }

    std::erase_if(view.lines, [](const map_state::link_fade &line) {
        return line.value.released();
    });

    for (std::size_t index = 0; index < segments.size(); ++index) {
        if (matched.at(index)) {
            continue;
        }

        map_state::link_fade line;
        line.shape = segments.at(index);
        line.value.sync(true);
        view.lines.push_back(line);
    }
}

void map_canvas_draw::draw_links(frame &frame, const map_state &view,
                                 const canvas_camera &camera) {
    for (const map_state::link_fade &line : view.lines) {
        const float opacity = line.value.current * camera.opacity;

        if (opacity <= 0.0F) {
            continue;
        }

        const link_segment &shape = line.shape;

        rect box = canvas_box(camera, static_cast<float>(shape.left),
                              static_cast<float>(shape.top),
                              static_cast<float>(shape.width),
                              static_cast<float>(shape.height));

        if (box.w < 1.0F) {
            box.x = box.center_x() - 0.5F;
            box.w = 1.0F;
        }

        if (box.h < 1.0F) {
            box.y = box.center_y() - 0.5F;
            box.h = 1.0F;
        }

        frame.surfaces().draw().fill(
            box, (shape.faint ? link_faint : link_solid).scaled_alpha(opacity));
    }
}

void map_canvas_draw::draw_scene_card(core::game &game, frame &frame,
                                      const data::scene &item,
                                      const link_card &place,
                                      const canvas_camera &camera,
                                      float opacity,
                                      const widget_state &interaction) {
    const rect content =
        canvas_box(camera, place.x, place.y, place.width, place.height);

    if (content.w <= 0.0F || content.h <= 0.0F) {
        return;
    }

    const float radius =
        std::max(1.0F, engine::ui::theme::card_radius * camera.ratio);

    const image asset = game.screens_ui().load_image(item.image);

    const card_geometry geom = card_geometry_flush(content, radius);

    card_surface_helpers::draw_card_face(frame, geom,
                                         {
                                             .image = asset.texture,
                                             .image_aspect = asset.aspect(),
                                             .fit = card_fit::Cover,
                                             .opacity = opacity,
                                         });

    card_surface_helpers::draw_card_feedback(frame, geom,
                                             {
                                                 .hover = interaction.hover,
                                                 .press = interaction.press,
                                                 .opacity = opacity,
                                             });

    const float unit = editor::zoom_max * camera.ratio;
    const float bar_height = editor::card_label_bar * unit;

    card_surface_helpers::draw_card_bar(
        frame, geom,
        {
            .name = item.name,
            .height = bar_height,
            .font = std::max(8, static_cast<int>(std::lround(
                                    editor::card_label_size * unit))),
            .clip = true,
            .opacity = opacity,
        });

    const float chip_size = editor::card_yaw_chip * unit;

    const rect chip{
        .x = content.right() - (editor::card_yaw_right * unit) - chip_size,
        .y = content.y + (editor::card_yaw_top * unit),
        .w = chip_size,
        .h = chip_size,
    };

    const corners chip_corners = engine::ui::uniform_corners(
        std::max(1.0F, card_chip_radius * camera.ratio));

    frame.surfaces().draw().fill_rounded(chip, chip_face.scaled_alpha(opacity),
                                         chip_corners);

    frame.surfaces().draw().stroke(
        chip, engine::ui::theme::border_strong.scaled_alpha(opacity),
        chip_corners, engine::ui::theme::stroke);

    const float arrow_size = chip_size * 0.44F;

    map_canvas_draw::draw_arrow(
        frame,
        {
            .x = chip.x + ((chip.w - arrow_size) * 0.5F),
            .y = chip.y + ((chip.h - arrow_size) * 0.5F),
            .w = arrow_size,
            .h = arrow_size,
        },
        yaw_step(item.yaw), engine::ui::theme::body_text.scaled_alpha(opacity));
}
} // namespace manotete::game::ui::detail
