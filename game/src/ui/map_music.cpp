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
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/play/music.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/map_edit_actions.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
/// Column anchors and control boxes of one music row.
struct music_row_boxes {
    float global_x = 0.0F;
    float preview_x = 0.0F;
    float delete_x = 0.0F;
    rect global_box;
    rect preview_box;
    rect delete_box;
};

/// Pure measurements of the music modal shell, header, list and footer.
struct music_modal_layout {
    float shell_height = 0.0F;
    float chrome = 0.0F;
    float rows_height = 0.0F;
    float list_height = 0.0F;
    float rows_width = 0.0F;
    float head_y = 0.0F;
    float global_x = 0.0F;
    float footer_y = 0.0F;
    rect list_box;
    rect add_box;
    rect name_head;
    rect close_box;
};
struct button_pair;

struct map_music_local {
    static void toggle_music_preview(core::game &game, std::size_t index);
    static void delete_music_track(core::game &game, std::size_t index);
    static void toggle_music_global(core::game &game, std::size_t index);
    static void sync_preview(core::game &game);

    static bool color_button(frame &frame, widget_id id, const rect &box,
                             std::string_view text, const button_pair &pair,
                             bool engaged, float opacity);

    static button_pair preview_button_pair();
    static button_pair delete_button_pair();
    static music_row_boxes measure_row_boxes(const rect &row);

    static music_modal_layout measure_modal(std::size_t count);

    static void draw_header_and_rows(frame &frame, core::game &game,
                                     const data::map &map_data,
                                     const rect &content,
                                     const music_modal_layout &layout,
                                     float opacity);

    static void draw_row(frame &frame, core::game &game,
                         const data::map &map_data, std::size_t index,
                         const rect &row, float opacity);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::corners;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::uniform_corners;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float panel_width = 560.0F;

/// The margin the dialog keeps from every edge of the window, so a
/// window shorter than the wanted panel clamps its list instead of pushing the
/// footer and the rows off screen.
constexpr float music_modal_margin = 12.0F;

constexpr float content_title_height = 80.0F;
constexpr float header_top = 8.0F;
constexpr float bar_header_height = 36.0F;
constexpr float head_top = 56.0F;
constexpr float head_height = 24.0F;
constexpr float list_top = 88.0F;
constexpr float list_max_height = 320.0F;
constexpr float row_height = 36.0F;
constexpr float row_pitch = 44.0F;
constexpr float row_inset = 8.0F;
constexpr float column_gap = 8.0F;
constexpr float preview_width = 78.0F;
constexpr float delete_width = 28.0F;
constexpr float global_width = 24.0F;
constexpr float empty_top = 34.0F;
constexpr float empty_height = 26.0F;
constexpr float footer_gap = 16.0F;
constexpr float button_height = 34.0F;
constexpr int head_size = 14;
constexpr float hover_speed = 8.0F;

/// The map editor's music preview as the owner of the audible track; its
/// address is the identity, so the preview only stops the track it started and
/// the music director's own background music survives the editor's teardown.
constexpr char music_preview_owner = 0;

/// The face and line color steps of one button, so the resting, hover and press
/// variants travel together instead of trading places in a long parameter list.
struct button_scheme {
    color face;
    color hover_face;
    color press_face;
    color line;
    color hover_line;
    color press_line;
    color tint;
};

/// Both complete color tiers of a mode button, bundled so the idle and engaged
/// steps can never trade places: the face glides between the tiers when the
/// engaged flag flips instead of snapping on the swap frame.
struct button_pair {
    button_scheme idle;
    button_scheme engaged;
};

/// Draws a button whose three color steps are given by the caller, so the stop
/// and delete faces can pair theme steps the plain button states never mix.
/// `engaged` names the tier pair's lit state; a button without one passes equal
/// tiers and the blend never moves.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param id Widget identifier carrying pressed state across frames.
/// @param box Rectangle the widget occupies in logical pixels.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param pair Read-only button_pair borrowed for the call.
/// @param engaged True to enable engaged; false to leave it off.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
bool map_music_local::color_button(frame &frame, widget_id id, const rect &box,
                                   std::string_view text,
                                   const button_pair &pair, bool engaged,
                                   float opacity) {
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

void map_music_local::toggle_music_preview(core::game &game,
                                           std::size_t index) {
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

        game.music_arbitrator()->claim(&music_preview_owner);
        game.map_editor().music_preview_index = index;
    } catch (const std::exception &) {
        game.editors_ui().stop_music_preview();
    }
}

void map_music_local::delete_music_track(core::game &game, std::size_t index) {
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

void map_music_local::toggle_music_global(core::game &game, std::size_t index) {
    data::map *map_data = game.current_map();

    if (map_data == nullptr || index >= map_data->musics.size()) {
        return;
    }

    data::music_track &track = map_data->musics.at(index);
    track.global = !track.global;
    std::ignore = game.data()->map_save(*map_data);
}

void map_music_local::sync_preview(core::game &game) {
    if (game.audio() != nullptr && game.audio()->music_failed() &&
        game.map_editor().music_preview_index.has_value()) {
        game.editors_ui().stop_music_preview();
    }
}

button_pair map_music_local::preview_button_pair() {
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

button_pair map_music_local::delete_button_pair() {
    const button_scheme delete_scheme{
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

music_row_boxes map_music_local::measure_row_boxes(const rect &row) {
    music_row_boxes boxes;
    boxes.delete_x = row.right() - delete_width;
    boxes.preview_x = boxes.delete_x - column_gap - preview_width;
    boxes.global_x = boxes.preview_x - column_gap - global_width;

    boxes.global_box = {
        .x = boxes.global_x,
        .y = row.y + ((row_height - global_width) * 0.5F),
        .w = global_width,
        .h = global_width,
    };

    boxes.preview_box = {
        .x = boxes.preview_x,
        .y = row.y + ((row_height - button_height) * 0.5F),
        .w = preview_width,
        .h = button_height,
    };

    boxes.delete_box = {
        .x = boxes.delete_x,
        .y = row.y + ((row_height - button_height) * 0.5F),
        .w = delete_width,
        .h = button_height,
    };

    return boxes;
}

music_modal_layout map_music_local::measure_modal(std::size_t count) {
    music_modal_layout layout;
    layout.rows_height = row_pitch * static_cast<float>(count);
    const float extra = count == 0 ? empty_top : 0.0F;

    layout.chrome =
        list_top + extra + footer_gap + engine::ui::theme::modal_footer_height;

    const float wanted_list =
        count == 0 ? 0.0F : std::min(list_max_height, layout.rows_height);

    layout.shell_height = content_title_height + layout.chrome + wanted_list;
    return layout;
}

void map_music_local::draw_header_and_rows(frame &frame, core::game &game,
                                           const data::map &map_data,
                                           const rect &content,
                                           const music_modal_layout &layout,
                                           float opacity) {
    const float head_y = content.y + head_top;
    const float delete_x = content.x + layout.rows_width - delete_width;
    const float preview_x = delete_x - column_gap - preview_width;
    const float global_x = preview_x - column_gap - global_width;

    const rect name_head{
        .x = content.x,
        .y = head_y,
        .w = global_x - column_gap - content.x,
        .h = head_height,
    };

    screen_helpers::label(
        frame, name_head, engine::i18n::tr(engine::i18n::key::musicName),
        head_size, engine::ui::theme::secondary.scaled_alpha(opacity));

    screen_helpers::label(
        frame,
        {.x = global_x, .y = head_y, .w = global_width, .h = head_height},
        engine::i18n::tr(engine::i18n::key::musicGlobalPlay), head_size,
        engine::ui::theme::secondary.scaled_alpha(opacity), text_align::Center);

    const std::size_t count = map_data.musics.size();

    const float offset = frame.scrolling().scroll_area(
        widget_key("music-scroll"), layout.list_box, layout.rows_height);

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{
            .x = content.x,
            .y = layout.list_box.y + row_inset +
                 (row_pitch * static_cast<float>(index)) - offset,
            .w = layout.rows_width,
            .h = row_height,
        };

        map_music_local::draw_row(frame, game, map_data, index, row, opacity);
    }

    frame.scrolling().scroll_area_end(
        widget_key("music-scroll"), layout.list_box,
        {.content_height = layout.rows_height, .offset = offset}, opacity);

    if (count == 0) {
        screen_helpers::label(
            frame,
            {
                .x = content.x,
                .y = content.y + list_top + empty_top,
                .w = content.w,
                .h = empty_height,
            },
            engine::i18n::tr(engine::i18n::key::musicEmpty),
            engine::ui::theme::body_size,
            engine::ui::theme::secondary.scaled_alpha(opacity));
    }
}

void map_music_local::draw_row(frame &frame, core::game &game,
                               const data::map &map_data, std::size_t index,
                               const rect &row, float opacity) {
    if (index >= map_data.musics.size()) {
        return;
    }

    const data::music_track &track = map_data.musics.at(index);
    widget_state &row_state = frame.state(widget_key("music-row", index));

    frame.approach(row_state.hover, engine::ui::glide{
                                        .target = frame.hot(row) ? 1.0F : 0.0F,
                                        .speed = hover_speed,
                                    });

    if (row_state.hover > 0.0F) {
        const float alpha = row_state.hover * std::clamp(opacity, 0.0F, 1.0F);

        frame.surfaces().draw().fill(
            row, engine::ui::theme::control_hover.with_alpha(
                     static_cast<std::uint8_t>(alpha * 255.0F)));
    }

    const music_row_boxes boxes = measure_row_boxes(row);

    form_helpers::elided_label(
        frame,
        {.x = row.x, .y = row.y, .w = boxes.global_x - row.x, .h = row_height},
        track.name, engine::ui::theme::body_size,
        engine::ui::theme::body_text.scaled_alpha(opacity));

    if (frame.buttons().checkbox(widget_key("music-global", index),
                                 boxes.global_box, track.global, true,
                                 opacity) != track.global) {
        map_music_local::toggle_music_global(game, index);
    }

    const bool previewing = game.map_editor().music_preview_index == index;

    const std::string_view preview_label =
        previewing ? engine::i18n::key::musicStopPreview
                   : engine::i18n::key::musicPreview;

    if (map_music_local::color_button(
            frame, widget_key("music-preview", index), boxes.preview_box,
            engine::i18n::tr(preview_label), preview_button_pair(), previewing,
            opacity)) {
        map_music_local::toggle_music_preview(game, index);
    }

    if (map_music_local::color_button(frame, widget_key("music-delete", index),
                                      boxes.delete_box, "×",
                                      delete_button_pair(), false, opacity)) {
        map_music_local::delete_music_track(game, index);
    }
}
} // namespace

void ui::editor_host::stop_music_preview() const {
    core::game &game = owner();

    if (!game.map_editor().music_preview_index.has_value()) {
        return;
    }

    game.map_editor().music_preview_index = std::nullopt;

    if (game.audio() != nullptr) {
        game.music_arbitrator()->release_music(*game.audio(),
                                               &music_preview_owner);
    }
}

void ui::editor_host::draw_map_music_modal(frame &frame,
                                           map_state &view) const {
    core::game &game = owner();
    data::map *map_data = game.current_map();

    if (map_data == nullptr) {
        return;
    }

    map_music_local::sync_preview(game);

    music_modal_layout layout =
        map_music_local::measure_modal(map_data->musics.size());

    const float opacity = engine::ui::modal_alpha(view.music_modal.current);
    const bool ready = game.map_editor().music_modal_open && opacity >= 1.0F;

    const dialog_window shell(frame,
                              {
                                  .width = panel_width,
                                  .height = layout.shell_height,
                                  .margin = music_modal_margin,
                              },
                              engine::i18n::tr(engine::i18n::key::mapMusic),
                              view.music_modal.current, ready);

    const rect content = shell.content();
    layout.list_height = std::max(0.0F, content.h - layout.chrome);

    layout.list_box = {
        .x = content.x,
        .y = content.y + list_top,
        .w = content.w,
        .h = layout.list_height,
    };

    layout.rows_width = engine::ui::widget_detail::scroll_content_width(
        layout.list_box, layout.rows_height);

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::musicAdd));

    layout.add_box = {
        .x = content.right() - add_width,
        .y = content.y + header_top,
        .w = add_width,
        .h = bar_header_height,
    };

    engine::ui::button_style add_style;
    add_style.alpha = opacity;

    if (frame.buttons().button(widget_key("music-add"), layout.add_box,
                               engine::i18n::tr(engine::i18n::key::musicAdd),
                               add_style)) {
        game.open_dialog(core::dialog_kind::MapMusic,
                         engine::i18n::key::filterMusic, "mp3;ogg");
    }

    map_music_local::draw_header_and_rows(frame, game, *map_data, content,
                                          layout, opacity);

    const float close_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::musicClose));

    const rect close_box{
        .x = content.right() - close_width,
        .y = content.bottom() - engine::ui::theme::modal_footer_height,
        .w = close_width,
        .h = engine::ui::theme::modal_footer_height,
    };

    engine::ui::button_style close_style;
    close_style.alpha = opacity;

    if (frame.buttons().button(widget_key("music-close"), close_box,
                               engine::i18n::tr(engine::i18n::key::musicClose),
                               close_style)) {
        game.map_editor().music_modal_open = false;
        game.editors_ui().stop_music_preview();
    }
}
} // namespace manotete::game::ui
