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
#include "manotete/game/core/state.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_script_panel_internal.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

/** The dropdown index of the teleport scene, None first. */
int teleport_index(const play_state &state) {
    return state.script_teleport + 1;
}

/** The counts line of the selected script, rebuilt only when the selection or
    the number it shows changes. */
std::string_view script_counts(play_state &state,
                               const play::script_entry &entry) {
    if (state.script_counts_scenes == entry.scenes &&
        state.script_counts_lines == entry.lines) {
        return state.script_counts;
    }

    const std::string scenes_text = std::to_string(entry.scenes);
    const std::string lines_text = std::to_string(entry.lines);

    state.script_counts = engine::i18n::format(
        key::playScriptLines, scenes_text.c_str(), lines_text.c_str());

    state.script_counts_scenes = entry.scenes;
    state.script_counts_lines = entry.lines;

    return state.script_counts;
}

/** Where the detail lines start and how visible they are; a struct so the two
    floats cannot trade places. */
struct details_lines {
    float top = 0.0f;
    float opacity = 1.0f;
};

/** The name, the counts and the status of the selected script, each one row
    below the previous; returns the top of the next row. */
float draw_script_details_lines(frame_state &frame, play_state &state,
                                const play::script_entry *selected,
                                std::string_view playing, const rect &details,
                                const details_lines &lines) {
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

    frame.text->draw(
        *frame.draw, shown_name,
        {.x = details.x, .y = top, .w = details.w, .h = section_height},
        name_style);

    float next = top + section_height + script_row_gap;

    if (selected == nullptr) {
        return next;
    }

    const std::string_view counts = script_counts(state, *selected);

    text_style counts_style = engine::ui::make_text_style(
        theme::body_size, theme::secondary.scaled_alpha(opacity),
        text_align::Left, engine::ui::row_height);

    frame.text->draw(*frame.draw, counts,
                     {.x = details.x,
                      .y = next,
                      .w = details.w,
                      .h = engine::ui::row_height},
                     counts_style);

    next += engine::ui::row_height + script_row_gap;

    const std::string_view status = script_status(*selected, playing);

    const engine::ui::color status_tint =
        playing.empty() && selected->synced && selected->published
            ? theme::accent
            : theme::secondary;

    text_style status_style = engine::ui::make_text_style(
        script_status_size, status_tint.scaled_alpha(opacity), text_align::Left,
        engine::ui::row_height);

    frame.text->draw(*frame.draw, status,
                     {.x = details.x,
                      .y = next,
                      .w = details.w,
                      .h = engine::ui::row_height},
                     status_style);

    return next + engine::ui::row_height + script_pane_gap;
}

/** The teleport target dropdown: the scene everybody moves to once the playback
    ends, chosen from the room map. */
void draw_script_teleport(frame_state &frame, play_state &state,
                          const rect &details, float top, bool ready,
                          std::string_view playing, float opacity) {
    /** The teleport label names a whole sentence in both languages, so it takes
        a line of its own instead of sharing one with the dropdown and standing
        clipped under it. */
    field_label(
        frame,
        {.x = details.x, .y = top, .w = details.w, .h = engine::ui::row_height},
        engine::i18n::tr(key::playScriptTeleport), opacity);

    const rect teleport_control{.x = details.x,
                                .y = top + engine::ui::row_height,
                                .w = details.w,
                                .h = engine::ui::row_height};

    dropdown_state teleport_dropdown;

    teleport_dropdown.open = state.script_teleport_dropdown_open;

    teleport_dropdown.selected = teleport_index(state);

    const std::vector<std::string> &teleport_options =
        *state.script_teleport_options;

    const int teleport_count = static_cast<int>(teleport_options.size());

    const std::string_view teleport_shown =
        teleport_options[static_cast<std::size_t>(
            std::clamp(teleport_dropdown.selected, 0, teleport_count - 1))];

    const bool teleport_enabled = ready && playing.empty();

    engine::ui::dropdown_button(
        frame, widget_key("play-script-teleport"), teleport_control,
        teleport_shown, teleport_dropdown.open, teleport_enabled, opacity);

    const int teleport_picked = dropdown_animated(
        frame, widget_key("play-script-teleport"), teleport_control,
        state.script_teleport_options, teleport_dropdown, opacity);

    state.script_teleport_dropdown_open = teleport_dropdown.open;

    if (teleport_picked >= 0 && teleport_enabled) {
        state.script_teleport = teleport_picked - 1;
    }
}

/** The play control: it starts the selected script, or stops the one playing,
    and stays disabled until the selection can be played. */
void draw_script_action_button(frame_state &frame, play_state &state,
                               play::driver *driver, const rect &action_box,
                               const play::script_entry *selected,
                               std::string_view playing, bool ready,
                               float opacity) {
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

    if (!engine::ui::button(frame, widget_key("play-script-action"), action_box,
                            action_label, action_style)) {
        return;
    }

    if (!ready) {
        return;
    }

    state.script_refresh_delay = 0.0f;

    if (!playing.empty()) {
        driver->submit_script_stop();
        return;
    }

    if (playable) {
        driver->submit_script_play(state.script_selected,
                                   state.script_teleport);
    }
}
} // namespace

/** The right pane: the selected script's details, its teleport target and the
    play control. */
void draw_script_details_pane(frame_state &frame, play_state &state,
                              play::driver *driver, const rect &pane,
                              const play::script_entry *selected,
                              std::string_view playing, bool ready,
                              float opacity) {
    draw_pane_face(frame, pane, opacity);

    const rect pane_inner = pane.inset(bots_text_padding);

    label(frame,
          {.x = pane_inner.x,
           .y = pane_inner.y,
           .w = pane_inner.w,
           .h = section_height},
          engine::i18n::tr(key::playScriptDetails), theme::body_size,
          theme::secondary.scaled_alpha(opacity), text_align::Left);

    const rect pane_body{.x = pane_inner.x,
                         .y = pane_inner.y + section_height + row_gap,
                         .w = pane_inner.w,
                         .h = pane_inner.bottom() - section_height - row_gap -
                              pane_inner.y};

    const float action_height = 56.0f;

    const rect action_box{.x = pane_body.x,
                          .y = pane_body.bottom() - action_height,
                          .w = pane_body.w,
                          .h = action_height};

    const rect details{.x = pane_body.x,
                       .y = pane_body.y,
                       .w = pane_body.w,
                       .h = action_box.y - script_pane_gap - pane_body.y};

    const float details_top =
        draw_script_details_lines(frame, state, selected, playing, details,
                                  {.top = details.y, .opacity = opacity});

    draw_script_teleport(frame, state, details, details_top, ready, playing,
                         opacity);

    draw_script_action_button(frame, state, driver, action_box, selected,
                              playing, ready, opacity);
}
} // namespace manotete::game::ui
