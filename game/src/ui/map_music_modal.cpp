#include "manotete/game/ui/map_music_modal.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::uniform_corners;
using engine::ui::widget_key;
using engine::ui::widget_state;
} // namespace

bool map_music_modal::color_button(frame &frame, widget_id id, const rect &box,
                                   std::string_view text,
                                   const map_music_modal::button_pair &pair,
                                   bool engaged, float opacity) {
    widget_state &state = frame.state(id);
    const bool activated = frame.buttons().pressable(id, box, state, true);
    const corners radius = uniform_corners(engine::ui::theme::control_radius);
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    const float lift = frame.buttons().approach_select(state, engaged);

    const color rest = engine::ui::mix(pair.idle.face, pair.engaged.face, lift);

    const color rest_hover =
        engine::ui::mix(pair.idle.hover_face, pair.engaged.hover_face, lift);

    const color rest_press =
        engine::ui::mix(pair.idle.press_face, pair.engaged.press_face, lift);

    const color rest_line =
        engine::ui::mix(pair.idle.line, pair.engaged.line, lift);

    const color rest_line_hover =
        engine::ui::mix(pair.idle.hover_line, pair.engaged.hover_line, lift);

    const color rest_line_press =
        engine::ui::mix(pair.idle.press_line, pair.engaged.press_line, lift);

    const color tint = engine::ui::mix(pair.idle.tint, pair.engaged.tint, lift);

    const color mixed_face =
        engine::ui::mix(engine::ui::mix(rest, rest_hover, state.hover),
                        rest_press, state.press);

    const color mixed_line = engine::ui::mix(
        engine::ui::mix(rest_line, rest_line_hover, state.hover),
        rest_line_press, state.press);

    frame.surfaces().draw().fill_rounded(box, mixed_face.scaled_alpha(alpha),
                                         radius);

    frame.surfaces().draw().stroke(box, mixed_line.scaled_alpha(alpha), radius,
                                   engine::ui::theme::stroke);

    screen_helpers::label(frame,
                          box.inset(engine::ui::theme::stroke, 0.0F,
                                    engine::ui::theme::stroke, 0.0F),
                          text, engine::ui::theme::body_size,
                          tint.scaled_alpha(alpha), text_align::Center);

    return activated;
}

void map_music_modal::toggle_preview(core::game &game, std::size_t index) {
    data::map *map_data = game.current_map();

    if (map_data == nullptr || index >= map_data->musics.size() ||
        game.audio() == nullptr) {
        return;
    }

    if (game.map_editor().music_preview_index == index) {
        game.editors_ui().stop_music_preview();
        return;
    }

    const data::music_track &track = map_data->musics.at(index);

    try {
        game.audio()->play_music(game.data()->path(track.rel), track.gain,
                                 true);

        game.music_arbitrator()->claim(&map_music_modal::music_preview_owner);
        game.map_editor().music_preview_index = index;
    } catch (const std::exception &) {
        game.editors_ui().stop_music_preview();
    }
}

void map_music_modal::delete_track(core::game &game, std::size_t index) {
    data::map *map_data = game.current_map();

    if (map_data == nullptr || index >= map_data->musics.size()) {
        return;
    }

    const std::string relative = map_data->musics.at(index).rel;
    core::map_editor_state &editor_state = game.map_editor();

    if (editor_state.music_preview_index == index) {
        game.editors_ui().stop_music_preview();
    } else if (editor_state.music_preview_index.has_value() &&
               editor_state.music_preview_index.value() > index) {
        --editor_state.music_preview_index.value();
    }

    map_data->music_remove(index);

    if (!relative.empty()) {
        engine::platform::file::file_io::remove(game.data()->path(relative));
    }

    std::ignore = game.data()->map_save(*map_data);
}

void map_music_modal::toggle_global(core::game &game, std::size_t index) {
    data::map *map_data = game.current_map();

    if (map_data == nullptr || index >= map_data->musics.size()) {
        return;
    }

    data::music_track &track = map_data->musics.at(index);
    track.global = !track.global;
    std::ignore = game.data()->map_save(*map_data);
}

void map_music_modal::sync_preview(core::game &game) {
    if (game.audio() != nullptr && game.audio()->music_failed() &&
        game.map_editor().music_preview_index.has_value()) {
        game.editors_ui().stop_music_preview();
    }
}

map_music_modal::button_pair map_music_modal::preview_button_pair() {
    return {
        .idle =
            {
                .face = engine::ui::theme::control,
                .hover_face = engine::ui::theme::control_hover,
                .press_face = engine::ui::theme::control_press,
                .line = engine::ui::theme::border,
                .hover_line = engine::ui::theme::border_hover,
                .press_line = engine::ui::theme::border_press,
                .tint = engine::ui::theme::body_text,
            },
        .engaged =
            {
                .face = engine::ui::theme::primary,
                .hover_face = engine::ui::theme::primary_hover,
                .press_face = engine::ui::theme::primary_press,
                .line = engine::ui::theme::border_strong,
                .hover_line = engine::ui::theme::border_primary_hover,
                .press_line = engine::ui::theme::border_strong,
                .tint = engine::ui::theme::on_primary,
            },
    };
}

map_music_modal::button_pair map_music_modal::delete_button_pair() {
    const map_music_modal::button_scheme delete_scheme{
        .face = engine::ui::theme::danger_press,
        .hover_face = engine::ui::theme::danger,
        .press_face = engine::ui::theme::danger_deep,
        .line = engine::ui::theme::danger_deep,
        .hover_line = engine::ui::theme::danger,
        .press_line = engine::ui::theme::danger_deep,
        .tint = engine::ui::theme::on_danger,
    };

    return {.idle = delete_scheme, .engaged = delete_scheme};
}

map_music_modal::music_row_boxes
map_music_modal::measure_row_boxes(const rect &row) {
    map_music_modal::music_row_boxes boxes;
    boxes.delete_x = row.right() - map_music_modal::music_delete_width;

    boxes.preview_x = boxes.delete_x - map_music_modal::music_column_gap -
                      map_music_modal::music_preview_width;

    boxes.global_x = boxes.preview_x - map_music_modal::music_column_gap -
                     map_music_modal::music_global_width;

    boxes.global_box = {
        .x = boxes.global_x,
        .y = row.y + ((map_music_modal::music_row_height -
                       map_music_modal::music_global_width) *
                      0.5F),
        .w = map_music_modal::music_global_width,
        .h = map_music_modal::music_global_width,
    };

    boxes.preview_box = {
        .x = boxes.preview_x,
        .y = row.y + ((map_music_modal::music_row_height -
                       map_music_modal::music_button_height) *
                      0.5F),
        .w = map_music_modal::music_preview_width,
        .h = map_music_modal::music_button_height,
    };

    boxes.delete_box = {
        .x = boxes.delete_x,
        .y = row.y + ((map_music_modal::music_row_height -
                       map_music_modal::music_button_height) *
                      0.5F),
        .w = map_music_modal::music_delete_width,
        .h = map_music_modal::music_button_height,
    };

    return boxes;
}

map_music_modal::music_modal_layout
map_music_modal::measure_modal(std::size_t count) {
    map_music_modal::music_modal_layout layout;

    layout.rows_height =
        map_music_modal::music_row_pitch * static_cast<float>(count);

    const float extra = count == 0 ? map_music_modal::music_empty_top : 0.0F;

    layout.chrome = map_music_modal::music_list_top + extra +
                    map_music_modal::music_footer_gap +
                    engine::ui::theme::modal_footer_height;

    const float wanted_list =
        count == 0 ? 0.0F
                   : std::min(map_music_modal::music_list_max_height,
                              layout.rows_height);

    layout.shell_height = map_music_modal::music_content_title_height +
                          layout.chrome + wanted_list;

    return layout;
}

void map_music_modal::draw_header_and_rows(
    frame &frame, core::game &game, const data::map &map_data,
    const rect &content, const map_music_modal::music_modal_layout &layout,
    float opacity) {
    const float head_y = content.y + map_music_modal::music_head_top;

    const float delete_x =
        content.x + layout.rows_width - map_music_modal::music_delete_width;

    const float preview_x = delete_x - map_music_modal::music_column_gap -
                            map_music_modal::music_preview_width;

    const float global_x = preview_x - map_music_modal::music_column_gap -
                           map_music_modal::music_global_width;

    const rect name_head{
        .x = content.x,
        .y = head_y,
        .w = global_x - map_music_modal::music_column_gap - content.x,
        .h = map_music_modal::music_head_height,
    };

    screen_helpers::label(frame, name_head,
                          engine::i18n::tr(engine::i18n::key::musicName),
                          map_music_modal::music_head_size,
                          engine::ui::theme::secondary.scaled_alpha(opacity));

    screen_helpers::label(frame,
                          {
                              .x = global_x,
                              .y = head_y,
                              .w = map_music_modal::music_global_width,
                              .h = map_music_modal::music_head_height,
                          },
                          engine::i18n::tr(engine::i18n::key::musicGlobalPlay),
                          map_music_modal::music_head_size,
                          engine::ui::theme::secondary.scaled_alpha(opacity),
                          text_align::Center);

    const std::size_t count = map_data.musics.size();

    const float offset = frame.scrolling().scroll_area(
        widget_key("music-scroll"), layout.list_box, layout.rows_height);

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{
            .x = content.x,
            .y =
                layout.list_box.y + map_music_modal::music_row_inset +
                (map_music_modal::music_row_pitch * static_cast<float>(index)) -
                offset,
            .w = layout.rows_width,
            .h = map_music_modal::music_row_height,
        };

        map_music_modal::draw_row(frame, game, map_data, index, row, opacity);
    }

    frame.scrolling().scroll_area_end(
        widget_key("music-scroll"), layout.list_box,
        {.content_height = layout.rows_height, .offset = offset}, opacity);

    if (count == 0) {
        screen_helpers::label(
            frame,
            {
                .x = content.x,
                .y = content.y + map_music_modal::music_list_top +
                     map_music_modal::music_empty_top,
                .w = content.w,
                .h = map_music_modal::music_empty_height,
            },
            engine::i18n::tr(engine::i18n::key::musicEmpty),
            engine::ui::theme::body_size,
            engine::ui::theme::secondary.scaled_alpha(opacity));
    }
}

void map_music_modal::draw_row(frame &frame, core::game &game,
                               const data::map &map_data, std::size_t index,
                               const rect &row, float opacity) {
    if (index >= map_data.musics.size()) {
        return;
    }

    const data::music_track &track = map_data.musics.at(index);
    widget_state &row_state = frame.state(widget_key("music-row", index));

    frame.approach(row_state.hover,
                   engine::ui::glide{
                       .target = frame.hot(row) ? 1.0F : 0.0F,
                       .speed = map_music_modal::music_hover_speed,
                   });

    if (row_state.hover > 0.0F) {
        const float alpha = row_state.hover * std::clamp(opacity, 0.0F, 1.0F);

        frame.surfaces().draw().fill(
            row, engine::ui::theme::control_hover.with_alpha(
                     static_cast<std::uint8_t>(alpha * 255.0F)));
    }

    const map_music_modal::music_row_boxes boxes = measure_row_boxes(row);

    form_helpers::elided_label(
        frame,
        {
            .x = row.x,
            .y = row.y,
            .w = boxes.global_x - row.x,
            .h = map_music_modal::music_row_height,
        },
        track.name, engine::ui::theme::body_size,
        engine::ui::theme::body_text.scaled_alpha(opacity));

    if (frame.buttons().checkbox(widget_key("music-global", index),
                                 boxes.global_box, track.global, true,
                                 opacity) != track.global) {
        map_music_modal::toggle_global(game, index);
    }

    const bool previewing = game.map_editor().music_preview_index == index;

    const std::string_view preview_label =
        previewing ? engine::i18n::key::musicStopPreview
                   : engine::i18n::key::musicPreview;

    if (map_music_modal::color_button(
            frame, widget_key("music-preview", index), boxes.preview_box,
            engine::i18n::tr(preview_label), preview_button_pair(), previewing,
            opacity)) {
        map_music_modal::toggle_preview(game, index);
    }

    if (map_music_modal::color_button(frame, widget_key("music-delete", index),
                                      boxes.delete_box, "×",
                                      delete_button_pair(), false, opacity)) {
        map_music_modal::delete_track(game, index);
    }
}
} // namespace manotete::game::ui
