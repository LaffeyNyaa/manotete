#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;
} // namespace

/// The dropdown index of the teleport scene, None first.
/// @param state Read-only state consulted for this frame.
/// @return Computed count or index.
int teleport_index(const play_view &state) {
    return state.script_teleport().value_or(-1) + 1;
}

/// The counts line of the selected script, rebuilt only when the selection or
/// the number it shows changes.
/// @param entry Single element of the caller's collection, read only.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
/// @throws std::bad_alloc when allocating state or buffers.
std::string_view play_view::script_counts(const play::script_entry &entry) {
    play_view &state = *this;

    if (state.script_counts_scenes() == entry.scenes &&
        state.script_counts_lines() == entry.lines) {
        return state.script_counts();
    }

    const std::string scenes_text = std::to_string(entry.scenes);
    const std::string lines_text = std::to_string(entry.lines);

    state.script_counts() =
        engine::i18n::format(key::playScriptLines, scenes_text, lines_text);

    state.script_counts_scenes() = entry.scenes;
    state.script_counts_lines() = entry.lines;

    return state.script_counts();
}

/// Where the detail lines start and how visible they are; a struct so the two
/// floats cannot trade places.
/// The name, the counts and the status of the selected script, each one row
/// below the previous; returns the top of the next row.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param selected True when the row or option currently has selection.
/// @param playing True while playback or a recording is active.
/// @param details Read-only rect borrowed for the call.
/// @param lines Read-only details_lines borrowed for the call.
/// @return Computed value in the units of the surrounding layout.
/// @throws std::exception when a called operation fails or allocates.
float play_view::draw_script_details_lines(frame &frame,
                                           const play::script_entry *selected,
                                           std::string_view playing,
                                           const rect &details,
                                           const details_lines &lines) {
    play_view &state = *this;
    const float top = lines.top;
    const float opacity = lines.opacity;

    text_style name_style = engine::ui::make_text_style(
        theme::section_size,
        (selected != nullptr ? theme::body_text : theme::secondary)
            .scaled_alpha(opacity),
        text_align::Left, section_height, engine::ui::font_face::Title);

    name_style.ellipsis = true;

    const std::string_view shown_name =
        selected != nullptr ? std::string_view(selected->name)
                            : engine::i18n::tr(key::playScriptEmpty);

    frame.surfaces().text().draw(
        frame.surfaces().draw(), shown_name,
        {.x = details.x, .y = top, .w = details.w, .h = section_height},
        name_style);

    float next = top + section_height + play_script_panel::script_row_gap;

    if (selected == nullptr) {
        return next;
    }

    const std::string_view counts = state.script_counts(*selected);

    text_style counts_style = engine::ui::make_text_style(
        theme::body_size, theme::secondary.scaled_alpha(opacity),
        text_align::Left, engine::ui::row_height);

    frame.surfaces().text().draw(frame.surfaces().draw(), counts,
                                 {
                                     .x = details.x,
                                     .y = next,
                                     .w = details.w,
                                     .h = engine::ui::row_height,
                                 },
                                 counts_style);

    next += engine::ui::row_height + play_script_panel::script_row_gap;

    const std::string_view status =
        play_script_panel::script_status(*selected, playing);

    const engine::ui::color status_tint =
        playing.empty() && selected->synced && selected->published
            ? theme::body_text_hover
            : theme::secondary;

    text_style status_style =
        engine::ui::make_text_style(play_script_panel::script_status_size,
                                    status_tint.scaled_alpha(opacity),
                                    text_align::Left, engine::ui::row_height);

    frame.surfaces().text().draw(frame.surfaces().draw(), status,
                                 {
                                     .x = details.x,
                                     .y = next,
                                     .w = details.w,
                                     .h = engine::ui::row_height,
                                 },
                                 status_style);

    return next + engine::ui::row_height + play_script_panel::script_pane_gap;
}

/// The teleport target dropdown: the scene everybody moves to once the playback
/// ends, chosen from the room map.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param details Read-only rect borrowed for the call.
/// @param top Top edge in logical pixels.
/// @param ready True when the action is enabled and acknowledged.
/// @param playing True while playback or a recording is active.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_script_teleport(frame &frame, const rect &details,
                                     float top, bool ready,
                                     std::string_view playing, float opacity) {
    play_view &state = *this;

    // The teleport label names a whole sentence in both languages, so it takes
    // a line of its own instead of sharing one with the dropdown and standing
    // clipped under it.
    screen_helpers::field_label(
        frame,
        {.x = details.x, .y = top, .w = details.w, .h = engine::ui::row_height},
        engine::i18n::tr(key::playScriptTeleport), opacity);

    const rect teleport_control{
        .x = details.x,
        .y = top + engine::ui::row_height,
        .w = details.w,
        .h = engine::ui::row_height,
    };

    dropdown_state teleport_dropdown;

    teleport_dropdown.open = state.script_teleport_dropdown_open();

    teleport_dropdown.selected = teleport_index(state);

    const bool teleport_enabled = ready && playing.empty();

    form_helpers::dropdown_field(
        frame, widget_key("play-script-teleport"), teleport_control,
        state.script_teleport_options(), teleport_dropdown,
        [&state, teleport_enabled](int picked) {
            if (!teleport_enabled) {
                return;
            }

            state.script_teleport() =
                picked <= 0 ? std::nullopt : std::optional<int>(picked - 1);
        },
        teleport_enabled, opacity);

    state.script_teleport_dropdown_open() = teleport_dropdown.open;
}

/// The play control: it starts the selected script, or stops the one playing,
/// and stays disabled until the selection can be played.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @param action_box Read-only rect borrowed for the call.
/// @param selected True when the row or option currently has selection.
/// @param playing True while playback or a recording is active.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
void play_view::draw_script_action_button(frame &frame,
                                          play::room_driver *driver,
                                          const rect &action_box,
                                          const play::script_entry *selected,
                                          std::string_view playing, bool ready,
                                          float opacity) {
    play_view &state = *this;

    const bool playable = selected != nullptr && selected->added &&
                          selected->published && selected->synced &&
                          playing.empty();

    const std::string_view action_label =
        playing.empty() ? engine::i18n::tr(key::playScriptPlay)
                        : engine::i18n::tr(key::playScriptStop);

    button_style action_style;
    action_style.alpha = opacity;
    action_style.primary = playing.empty();
    action_style.font_size = 22;
    action_style.disabled = playing.empty() && !playable;

    if (!frame.buttons().button(widget_key("play-script-action"), action_box,
                                action_label, action_style)) {
        return;
    }

    if (!ready) {
        return;
    }

    state.script_refresh_delay() = 0.0F;

    if (!playing.empty()) {
        driver->submit_script_stop();
        return;
    }

    if (playable) {
        driver->submit_script_play(state.script_selected(),
                                   state.script_teleport());
    }
}

/// The right pane: the selected script's details, its teleport target and the
/// play control.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param driver Room driver submitting actions on the caller's behalf.
/// @param pane Sub-pane rectangle whose rows are drawn.
/// @param selected True when the row or option currently has selection.
/// @param playing True while playback or a recording is active.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_script_details_pane(frame &frame,
                                         play::room_driver *driver,
                                         const rect &pane,
                                         const play::script_entry *selected,
                                         std::string_view playing, bool ready,
                                         float opacity) {
    play_view &state = *this;
    play_shared_helpers::draw_pane_face(frame, pane, opacity);

    const rect pane_inner = pane.inset(bots_text_padding);

    screen_helpers::label(
        frame,
        {
            .x = pane_inner.x,
            .y = pane_inner.y,
            .w = pane_inner.w,
            .h = section_height,
        },
        engine::i18n::tr(key::playScriptDetails), theme::body_size,
        theme::secondary.scaled_alpha(opacity), text_align::Left);

    const rect pane_body{
        .x = pane_inner.x,
        .y = pane_inner.y + section_height + row_gap,
        .w = pane_inner.w,
        .h = pane_inner.bottom() - section_height - row_gap - pane_inner.y,
    };

    const float action_height = 56.0F;

    const rect action_box{
        .x = pane_body.x,
        .y = pane_body.bottom() - action_height,
        .w = pane_body.w,
        .h = action_height,
    };

    const rect details{
        .x = pane_body.x,
        .y = pane_body.y,
        .w = pane_body.w,
        .h = action_box.y - play_script_panel::script_pane_gap - pane_body.y,
    };

    const float details_top =
        state.draw_script_details_lines(frame, selected, playing, details,
                                        {.top = details.y, .opacity = opacity});

    state.draw_script_teleport(frame, details, details_top, ready, playing,
                               opacity);

    state.draw_script_action_button(frame, driver, action_box, selected,
                                    playing, ready, opacity);
}
} // namespace manotete::game::ui
