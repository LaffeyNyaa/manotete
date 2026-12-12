#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/play/music.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/map_edit_actions.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::rgb;
using engine::ui::text_align;
using engine::ui::uniform_corners;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float panel_width = 560.0f;
constexpr float content_title_height = 80.0f;
constexpr float header_top = 8.0f;
constexpr float bar_header_height = 36.0f;
constexpr float head_top = 56.0f;
constexpr float head_height = 24.0f;
constexpr float list_top = 88.0f;
constexpr float list_max_height = 320.0f;
constexpr float row_height = 36.0f;
constexpr float row_pitch = 44.0f;
constexpr float row_inset = 8.0f;
constexpr float column_gap = 8.0f;
constexpr float preview_width = 78.0f;
constexpr float delete_width = 28.0f;
constexpr float global_width = 24.0f;
constexpr float empty_top = 34.0f;
constexpr float empty_height = 26.0f;
constexpr float footer_gap = 16.0f;
constexpr float button_height = 34.0f;
constexpr int head_size = 14;
constexpr int body_size = 18;
constexpr float hover_speed = 8.0f;

const color delete_face = rgb(0xA61C28);
const color delete_hover_face = rgb(0xD42A3A);
const color delete_press_face = rgb(0x5E0A10);
const color delete_line = rgb(0x7A1018);

/** The map editor's music preview as the owner of the audible track; its
    address is the identity, so the preview only stops the track it started and
    the music director's own background music survives the editor's teardown. */
constexpr char music_preview_owner = 0;

/** The face and line color steps of one button, so the resting, hover and press
    variants travel together instead of trading places in a long parameter list.
 */
struct button_scheme {
    color face;
    color hover_face;
    color press_face;
    color line;
    color hover_line;
    color press_line;
    color tint;
};

/** Draws a button whose three color steps are given instead of coming from the
    theme, which only offers the neutral and the primary scheme. */
bool color_button(frame_state &frame, widget_id id, const rect &box,
                  std::string_view text, const button_scheme &scheme,
                  float opacity) {
    widget_state &state = frame.state(id);
    const bool activated = engine::ui::pressable(frame, id, box, state, true);
    const corners radius = uniform_corners(engine::ui::theme::control_radius);
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    const color mixed_face = engine::ui::mix(
        engine::ui::mix(scheme.face, scheme.hover_face, state.hover),
        scheme.press_face, state.press);

    const color mixed_line = engine::ui::mix(
        engine::ui::mix(scheme.line, scheme.hover_line, state.hover),
        scheme.press_line, state.press);

    frame.draw->fill_rounded(box, mixed_face.scaled_alpha(alpha), radius);

    frame.draw->stroke(box, mixed_line.scaled_alpha(alpha), radius,
                       engine::ui::theme::stroke);

    label(frame,
          box.inset(engine::ui::theme::stroke, 0.0f, engine::ui::theme::stroke,
                    0.0f),
          text, body_size, scheme.tint.scaled_alpha(alpha), text_align::Center);

    return activated;
}

void toggle_music_preview(core::state &game, std::size_t index) {
    data::map *map_data = editor::current_map(game);

    if (map_data == nullptr || index >= map_data->musics.size() ||
        game.audio == nullptr) {
        return;
    }

    if (game.map_editor.music_preview_index == index) {
        stop_music_preview(game);
        return;
    }

    const data::music_track &track = map_data->musics[index];

    try {
        game.audio->play_music(game.data->path(track.rel), track.gain, true);
        play::claim_music(&music_preview_owner);
        game.map_editor.music_preview_index = index;
    } catch (const std::exception &) {
        stop_music_preview(game);
    }
}

void delete_music_track(core::state &game, std::size_t index) {
    data::map *map_data = editor::current_map(game);

    if (map_data == nullptr || index >= map_data->musics.size()) {
        return;
    }

    const std::string relative = map_data->musics[index].rel;
    core::map_editor_state &editor_state = game.map_editor;

    if (editor_state.music_preview_index == index) {
        stop_music_preview(game);
    } else if (editor_state.music_preview_index != SIZE_MAX &&
               editor_state.music_preview_index > index) {
        --editor_state.music_preview_index;
    }

    map_data->music_remove(index);

    if (!relative.empty()) {
        engine::platform::file::remove(game.data->path(relative));
    }

    game.data->map_save(*map_data);
}

void toggle_music_global(core::state &game, std::size_t index) {
    data::map *map_data = editor::current_map(game);

    if (map_data == nullptr || index >= map_data->musics.size()) {
        return;
    }

    data::music_track &track = map_data->musics[index];
    track.global = !track.global;
    game.data->map_save(*map_data);
}

void sync_preview(core::state &game) {
    if (game.audio != nullptr && game.audio->music_failed() &&
        game.map_editor.music_preview_index != SIZE_MAX) {
        stop_music_preview(game);
    }
}

void draw_row(frame_state &frame, core::state &game, const data::map &map_data,
              std::size_t index, const rect &row, float opacity) {
    if (index >= map_data.musics.size()) {
        return;
    }

    const data::music_track &track = map_data.musics[index];
    const widget_id row_id = widget_key("music-row", index);
    widget_state &row_state = frame.state(row_id);
    const bool hot = frame.hot(row);

    frame.approach(
        row_state.hover,
        engine::ui::glide{.target = hot ? 1.0f : 0.0f, .speed = hover_speed});

    if (row_state.hover > 0.0f) {
        const float alpha = row_state.hover * std::clamp(opacity, 0.0f, 1.0f);

        frame.draw->fill(row, engine::ui::theme::control_hover.with_alpha(
                                  static_cast<std::uint8_t>(alpha * 255.0f)));
    }

    const float delete_x = row.right() - delete_width;
    const float preview_x = delete_x - column_gap - preview_width;
    const float global_x = preview_x - column_gap - global_width;

    label(frame,
          {.x = row.x, .y = row.y, .w = global_x - row.x, .h = row_height},
          track.name, body_size,
          engine::ui::theme::body_text.scaled_alpha(opacity));

    const rect global_box{.x = global_x,
                          .y = row.y + (row_height - global_width) * 0.5f,
                          .w = global_width,
                          .h = global_width};

    const bool global =
        engine::ui::checkbox(frame, widget_key("music-global", index),
                             global_box, track.global, true, opacity);

    if (global != track.global) {
        toggle_music_global(game, index);
    }

    const bool previewing = game.map_editor.music_preview_index == index;

    const rect preview_box{.x = preview_x,
                           .y = row.y + (row_height - button_height) * 0.5f,
                           .w = preview_width,
                           .h = button_height};

    if (previewing) {
        const button_scheme stop_scheme{.face = delete_face,
                                        .hover_face = engine::ui::theme::accent,
                                        .press_face = delete_face,
                                        .line = delete_line,
                                        .hover_line = engine::ui::theme::accent,
                                        .press_line = delete_line,
                                        .tint = engine::ui::theme::on_accent};

        if (color_button(frame, widget_key("music-preview", index), preview_box,
                         engine::i18n::tr(engine::i18n::key::musicStopPreview),
                         stop_scheme, opacity)) {
            stop_music_preview(game);
        }
    } else if (const button_scheme preview_scheme{
                   .face = engine::ui::theme::control,
                   .hover_face = engine::ui::theme::control_hover,
                   .press_face = engine::ui::theme::control_press,
                   .line = engine::ui::theme::border,
                   .hover_line = engine::ui::theme::border_hover,
                   .press_line = engine::ui::theme::border_press,
                   .tint = engine::ui::theme::body_text};
               color_button(frame, widget_key("music-preview", index),
                            preview_box,
                            engine::i18n::tr(engine::i18n::key::musicPreview),
                            preview_scheme, opacity)) {
        toggle_music_preview(game, index);
    }

    const rect delete_box{.x = delete_x,
                          .y = row.y + (row_height - button_height) * 0.5f,
                          .w = delete_width,
                          .h = button_height};

    if (const button_scheme delete_scheme{.face = delete_face,
                                          .hover_face = delete_hover_face,
                                          .press_face = delete_press_face,
                                          .line = delete_line,
                                          .hover_line = delete_hover_face,
                                          .press_line = delete_press_face,
                                          .tint = engine::ui::theme::on_accent};
        color_button(frame, widget_key("music-delete", index), delete_box, "×",
                     delete_scheme, opacity)) {
        delete_music_track(game, index);
    }
}
} // namespace

void stop_music_preview(core::state &game) {
    if (game.map_editor.music_preview_index == SIZE_MAX) {
        return;
    }

    game.map_editor.music_preview_index = SIZE_MAX;

    if (game.audio != nullptr) {
        play::release_music(*game.audio, &music_preview_owner);
    }
}

void draw_map_music_modal(core::state &game, frame_state &frame,
                          map_state &view) {
    data::map *map_data = editor::current_map(game);

    if (map_data == nullptr) {
        return;
    }

    sync_preview(game);

    const std::size_t count = map_data->musics.size();

    const float list_height =
        count == 0
            ? 0.0f
            : std::min(list_max_height, row_pitch * static_cast<float>(count));

    const float rows_height =
        count == 0 ? 0.0f : row_pitch * static_cast<float>(count);

    const float extra = count == 0 ? empty_top : 0.0f;

    const float content_height = list_top + list_height + extra + footer_gap +
                                 engine::ui::theme::modal_footer_height;

    const float height = content_title_height + content_height;

    const rect box{.x = (static_cast<float>(frame.dp_width) - panel_width) *
                        0.5f,
                   .y = (static_cast<float>(frame.dp_height) - height) * 0.5f,
                   .w = panel_width,
                   .h = height};

    const float opacity = engine::ui::modal_alpha(view.music_modal.current);

    const bool ready = game.map_editor.music_modal_open && opacity >= 1.0f;

    const engine::ui::modal_scope guard{frame, opacity, !ready};

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::mapMusic), opacity);

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::musicAdd));

    const rect add_box{.x = content.right() - add_width,
                       .y = content.y + header_top,
                       .w = add_width,
                       .h = bar_header_height};

    engine::ui::button_style add_style;
    add_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("music-add"), add_box,
                           engine::i18n::tr(engine::i18n::key::musicAdd),
                           add_style)) {
        core::open_dialog(game, core::dialog_kind::MapMusic,
                          engine::i18n::key::filterMusic, "mp3;ogg");
    }

    const float head_y = content.y + head_top;
    const float delete_x = content.right() - delete_width;
    const float preview_x = delete_x - column_gap - preview_width;
    const float global_x = preview_x - column_gap - global_width;

    const rect name_head{.x = content.x,
                         .y = head_y,
                         .w = global_x - column_gap - content.x,
                         .h = head_height};

    label(frame, name_head, engine::i18n::tr(engine::i18n::key::musicName),
          head_size, engine::ui::theme::secondary.scaled_alpha(opacity));

    label(frame,
          {.x = global_x, .y = head_y, .w = global_width, .h = head_height},
          engine::i18n::tr(engine::i18n::key::musicGlobalPlay), head_size,
          engine::ui::theme::secondary.scaled_alpha(opacity),
          text_align::Center);

    const rect list_box{.x = content.x,
                        .y = content.y + list_top,
                        .w = content.w,
                        .h = list_height};

    const float offset =
        count == 0 ? 0.0f
                   : engine::ui::scroll_area(frame, widget_key("music-scroll"),
                                             list_box, rows_height);

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{.x = content.x,
                       .y = list_box.y + row_inset +
                            row_pitch * static_cast<float>(index) - offset,
                       .w = content.w,
                       .h = row_height};

        draw_row(frame, game, *map_data, index, row, opacity);
    }

    if (count != 0) {
        engine::ui::scroll_area_end(
            frame, widget_key("music-scroll"), list_box,
            {.content_height = rows_height, .offset = offset}, opacity);
    }

    if (count == 0) {
        label(frame,
              {.x = content.x,
               .y = content.y + list_top + empty_top,
               .w = content.w,
               .h = empty_height},
              engine::i18n::tr(engine::i18n::key::musicEmpty), body_size,
              engine::ui::theme::secondary.scaled_alpha(opacity));
    }

    const float footer_y =
        content.y + list_top + list_height + extra + footer_gap;

    const float close_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::musicClose));

    const rect close_box{.x = content.right() - close_width,
                         .y = footer_y,
                         .w = close_width,
                         .h = engine::ui::theme::modal_footer_height};

    engine::ui::button_style close_style;
    close_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("music-close"), close_box,
                           engine::i18n::tr(engine::i18n::key::musicClose),
                           close_style)) {
        game.map_editor.music_modal_open = false;
        stop_music_preview(game);
    }
}
} // namespace manotete::game::ui
