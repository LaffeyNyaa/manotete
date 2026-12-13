#include "manotete/game/ui/map_edit_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/map_links.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::i18n::tr;
using engine::ui::color;
using engine::ui::corners;
using engine::ui::rgb;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float pi = std::numbers::pi_v<float>;

constexpr int card_chip_radius = 5;

const color chip_face = rgb(0x0B0B10);
const color link_solid = rgb(0x6F6F7A, 0x99);
const color link_faint = rgb(0x6F6F7A, 0x4D);
const color overlay_hover = rgb(0xFFFFFF, 0x29);
const color overlay_press = rgb(0x000000, 0x3D);

bool same_floor(float left, float right) {
    return std::lround(left / data::floor_height) ==
           std::lround(right / data::floor_height);
}

/** Folds what the metadata panel shows, so the canvas compares a hash instead
    of concatenating a fresh signature string every frame. */
std::uint64_t meta_source_hash(core::state &game, const data::map &map_data) {
    std::uint64_t hash = engine::core::fnv1a(map_data.name);

    hash = engine::core::fnv1a(map_data.thumbnail, hash);

    const auto texture = static_cast<std::uint32_t>(
        editor::resolve_texture(game, map_data.thumbnail.c_str()));

    hash = engine::core::fnv1a_bytes(&texture, sizeof(texture), {hash});

    for (const data::scene &item : map_data.scenes) {
        hash = engine::core::fnv1a(item.name, hash);

        const auto floor = static_cast<std::uint32_t>(
            std::lround(item.position.at(1) / data::floor_height));

        hash = engine::core::fnv1a_bytes(&floor, sizeof(floor), {hash});
    }

    const auto spawn = static_cast<std::uint32_t>(map_data.spawn_scene);

    hash = engine::core::fnv1a_bytes(&spawn, sizeof(spawn), {hash});

    return hash;
}

/** Folds the storey of every scene, so the sorted storey list is rebuilt only
    when a scene moves to another floor. */
std::uint64_t floor_source_hash(const data::map &map_data) {
    std::uint64_t hash = engine::core::fnv1a(map_data.id);

    for (const data::scene &item : map_data.scenes) {
        const auto floor = static_cast<std::uint32_t>(
            std::lround(item.position.at(1) / data::floor_height));

        hash = engine::core::fnv1a_bytes(&floor, sizeof(floor), {hash});
    }

    return hash;
}

/** Marks the off-storey scenes that keep a card on the shown storey, so their
    floor can be read instead of vanishing from the canvas. */
void mark_ghosts(const data::map &map_data, float floor_y,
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

bool same_segment(const link_segment &left, const link_segment &right) {
    return left.left == right.left && left.top == right.top &&
           left.width == right.width && left.height == right.height &&
           left.faint == right.faint;
}

/** The yaw arrow direction nearest to `yaw`, as canvas cards cannot rotate. */
int yaw_step(float yaw) {
    int step = static_cast<int>(std::lround(yaw * 180.0f / pi / 90.0f)) % 4;

    if (step < 0) {
        step += 4;
    }

    return step;
}

/** A solid triangle in `box`, pointing along `step` (0 up, 1 right, 2 down,
    3 left). The font has no rotated triangle, so it is drawn row by row. */
void draw_arrow(frame_state &frame, const rect &box, int step,
                const color &tint) {
    const int rows = std::max(1, static_cast<int>(std::lround(box.h)));
    const float row_height = box.h / static_cast<float>(rows);

    for (int row = 0; row < rows; ++row) {
        const auto position = static_cast<float>(row);
        const float centre = (position + 0.5f) / static_cast<float>(rows);
        const float y = box.y + (position * row_height);

        if (step == 1 || step == 3) {
            const float span =
                box.w * (1.0f - std::abs((centre * 2.0f) - 1.0f));

            const float x = step == 1 ? box.x : box.right() - span;

            frame.draw->fill({.x = x, .y = y, .w = span, .h = row_height},
                             tint);
        } else {
            const float grow = step == 0 ? centre : 1.0f - centre;
            const float span = box.w * grow;

            frame.draw->fill(
                {
                    .x = box.x + ((box.w - span) * 0.5f),
                    .y = y,
                    .w = span,
                    .h = row_height,
                },
                tint);
        }
    }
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

void sync_lines(frame_state &frame, map_state &view,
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
            line.value.target = 1.0f;
            found = true;

            break;
        }

        if (!found) {
            line.value.target = 0.0f;
        }

        advance_fade(frame, line.value);
    }

    std::erase_if(view.lines, [](const map_state::link_fade &line) {
        return line.value.target <= 0.0f && line.value.settled();
    });

    for (std::size_t index = 0; index < segments.size(); ++index) {
        if (matched.at(index)) {
            continue;
        }

        map_state::link_fade line;
        line.shape = segments.at(index);
        line.value = fade{.current = 0.0f, .target = 1.0f, .speed = 5.0f};
        view.lines.push_back(line);
    }
}

void draw_links(frame_state &frame, const map_state &view,
                const canvas_camera &camera) {
    for (const map_state::link_fade &line : view.lines) {
        const float opacity = line.value.current * camera.opacity;

        if (opacity <= 0.0f) {
            continue;
        }

        const link_segment &shape = line.shape;

        rect box = canvas_box(camera, static_cast<float>(shape.left),
                              static_cast<float>(shape.top),
                              static_cast<float>(shape.width),
                              static_cast<float>(shape.height));

        if (box.w < 1.0f) {
            box.x = box.center_x() - 0.5f;
            box.w = 1.0f;
        }

        if (box.h < 1.0f) {
            box.y = box.center_y() - 0.5f;
            box.h = 1.0f;
        }

        frame.draw->fill(
            box, (shape.faint ? link_faint : link_solid).scaled_alpha(opacity));
    }
}

void draw_scene_card(core::state &game, frame_state &frame,
                     const data::scene &item, const link_card &place,
                     const canvas_camera &camera, float opacity,
                     const widget_state &interaction) {
    const rect content =
        canvas_box(camera, place.x, place.y, place.width, place.height);

    if (content.w <= 0.0f || content.h <= 0.0f) {
        return;
    }

    const float radius =
        std::max(1.0f, engine::ui::theme::card_radius * camera.ratio);

    const float inner_radius = std::max(1.0f, radius - 1.0f);

    frame.draw->fill_gradient(
        content.inset(-engine::ui::theme::stroke),
        engine::ui::theme::card_top.scaled_alpha(opacity),
        engine::ui::theme::surface.scaled_alpha(opacity),
        engine::ui::uniform_corners(radius + engine::ui::theme::stroke));

    const image asset = load_image(game, item.image);
    engine::ui::image_style photo;
    photo.tint = rgb(0xFFFFFF).scaled_alpha(opacity);
    photo.radius = engine::ui::uniform_corners(inner_radius);
    photo.cover = true;
    draw_image(frame, asset, content, photo);

    if (interaction.hover > 0.0f) {
        frame.draw->fill_rounded(
            content, overlay_hover.scaled_alpha(opacity * interaction.hover),
            engine::ui::uniform_corners(radius));
    }

    if (interaction.press > 0.0f) {
        frame.draw->fill_rounded(
            content, overlay_press.scaled_alpha(opacity * interaction.press),
            engine::ui::uniform_corners(radius));
    }

    const float unit = editor::zoom_max * camera.ratio;
    const float bar_height = editor::card_label_bar * unit;

    const rect bar{
        .x = content.x,
        .y = content.bottom() - bar_height,
        .w = content.w,
        .h = bar_height,
    };

    frame.draw->fill_rounded(bar,
                             engine::ui::theme::card_bar.scaled_alpha(opacity),
                             corners{
                                 .top_left = 0.0f,
                                 .top_right = 0.0f,
                                 .bottom_right = inner_radius,
                                 .bottom_left = inner_radius,
                             });

    frame.draw->fill(
        {.x = bar.x, .y = bar.y, .w = bar.w, .h = engine::ui::theme::stroke},
        engine::ui::theme::card_bar_line.scaled_alpha(opacity));

    const text_style name_style = engine::ui::make_text_style(
        std::max(8,
                 static_cast<int>(std::lround(editor::card_label_size * unit))),
        engine::ui::theme::body_text.scaled_alpha(opacity), text_align::Center,
        bar_height);

    frame.draw->push_clip(bar);
    frame.text->draw(*frame.draw, item.name, bar, name_style);
    frame.draw->pop_clip();

    const float chip_size = editor::card_yaw_chip * unit;

    const rect chip{
        .x = content.right() - (editor::card_yaw_right * unit) - chip_size,
        .y = content.y + (editor::card_yaw_top * unit),
        .w = chip_size,
        .h = chip_size,
    };

    const corners chip_corners = engine::ui::uniform_corners(
        std::max(1.0f, card_chip_radius * camera.ratio));

    frame.draw->fill_rounded(chip, chip_face.scaled_alpha(opacity),
                             chip_corners);

    frame.draw->stroke(chip,
                       engine::ui::theme::border_strong.scaled_alpha(opacity),
                       chip_corners, engine::ui::theme::stroke);

    const float arrow_size = chip_size * 0.44f;

    draw_arrow(frame,
               {
                   .x = chip.x + ((chip.w - arrow_size) * 0.5f),
                   .y = chip.y + ((chip.h - arrow_size) * 0.5f),
                   .w = arrow_size,
                   .h = arrow_size,
               },
               yaw_step(item.yaw),
               engine::ui::theme::body_text.scaled_alpha(opacity));
}

/** The opacity a scene card fades to: ghosts stay dim, off-storey cards hide.
 */
float card_target_alpha(const link_card &place) {
    if (place.ghost) {
        return 0.4f;
    }

    return place.visible ? 1.0f : 0.0f;
}
} // namespace

void sync_meta(core::state &game, map_state &view,
               core::map_editor_state &editor, data::map &map_data) {
    const std::uint64_t meta_hash = meta_source_hash(game, map_data);

    if (view.synced_map != editor.map_index || !view.meta_ready ||
        view.meta_hash != meta_hash) {
        view.synced_map = editor.map_index;
        view.meta_ready = true;
        view.meta_hash = meta_hash;
        store_text(view.name.data(), view.name.size(), map_data.name);
        view.spawn_open = false;
    }

    const std::uint64_t floor_hash = floor_source_hash(map_data);

    if (view.floor_hash_valid && view.floor_hash == floor_hash &&
        (view.floors.empty() || editor.has_floor)) {
        return;
    }

    view.floor_hash = floor_hash;
    view.floor_hash_valid = true;
    view.floors = map_data.floors();

    std::optional<float> wanted;

    if (editor.has_floor) {
        wanted = editor.floor_y;
    } else if (const auto stored = editor.floor_memory.find(map_data.id);
               stored != editor.floor_memory.end()) {
        wanted = stored->second;
    }

    const int shown = core::remembered_floor_index(view.floors, wanted);

    if (shown < 0) {
        editor.floor_y = 0.0f;
        editor.has_floor = false;
        editor.floor_memory.erase(map_data.id);
        view.floor_open = false;

        return;
    }

    editor.floor_y = view.floors.at(static_cast<std::size_t>(shown));
    editor.has_floor = true;
}

void sync_canvas(frame_state &frame, map_state &view,
                 const core::map_editor_state &editor,
                 const data::map &map_data) {
    const float layout_unit = editor::map_scale * editor::zoom_max;
    const float card_width = editor::scene_card_width * editor::zoom_max;
    const float card_height = editor::scene_card_height * editor::zoom_max;

    mark_ghosts(map_data, editor.floor_y, view.ghosts);
    view.places.resize(map_data.scenes.size());

    for (std::size_t index = 0; index < map_data.scenes.size(); ++index) {
        const data::scene &item = map_data.scenes.at(index);
        link_card &place = view.places.at(index);

        place.x = item.position.at(0) * layout_unit;
        place.y = -item.position.at(2) * layout_unit;
        place.width = card_width;
        place.height = card_height;
        place.ghost = view.ghosts.at(index);

        place.visible =
            place.ghost || same_floor(item.position.at(1), editor.floor_y);
    }

    const std::vector<link_request> links =
        link_requests(map_data, editor.floor_y, view.places);

    const std::vector<link_segment> segments =
        build_segments(route_links(view.places, links));

    view.cards.resize(view.places.size());

    for (std::size_t index = 0; index < view.places.size(); ++index) {
        map_state::card_fade &card = view.cards.at(index);

        card.place = view.places.at(index);

        card.value.target = card_target_alpha(card.place);

        advance_fade(frame, card.value);
    }

    sync_lines(frame, view, segments);
}

void draw_canvas_body(core::state &game, frame_state &frame, map_state &view,
                      data::map &map_data, const map_layout &layout,
                      const canvas_camera &camera, bool assets_ready,
                      int hovered, bool card_pressed) {
    frame.draw->fill_rounded(
        layout.canvas, canvas_face,
        engine::ui::uniform_corners(engine::ui::theme::panel_radius));

    frame.draw->stroke(
        layout.canvas, engine::ui::theme::border,
        engine::ui::uniform_corners(engine::ui::theme::panel_radius),
        engine::ui::theme::stroke);

    frame.draw->push_clip(layout.canvas_inner);

    if (assets_ready && camera.opacity > 0.0f) {
        draw_links(frame, view, camera);

        for (std::size_t index = 0;
             index < view.cards.size() && index < map_data.scenes.size();
             ++index) {
            const bool active_card = std::cmp_equal(hovered, index);

            widget_state &interaction =
                frame.state(widget_key("map-scene-card", index));

            frame.approach(interaction.hover,
                           engine::ui::glide{
                               .target = active_card ? 1.0f : 0.0f,
                               .speed = 8.0f,
                           });

            frame.approach(
                interaction.press,
                engine::ui::glide{
                    .target = card_pressed && active_card ? 1.0f : 0.0f,
                    .speed = engine::ui::card_press_speed,
                });

            const float opacity =
                view.cards.at(index).value.current * camera.opacity;

            if (opacity <= 0.0f) {
                continue;
            }

            draw_scene_card(game, frame, map_data.scenes.at(index),
                            view.cards.at(index).place, camera, opacity,
                            interaction);
        }
    }

    frame.draw->pop_clip();

    if (!assets_ready || !view.canvas_fade.settled()) {
        const float alpha = 1.0f - view.canvas_fade.current;

        frame.draw->fill(layout.canvas_inner, canvas_face.scaled_alpha(alpha));

        label(frame, layout.canvas_inner, tr(engine::i18n::key::loadingTitle),
              engine::ui::theme::body_size,
              engine::ui::theme::secondary.scaled_alpha(alpha),
              text_align::Center);
    }
}
} // namespace manotete::game::ui
