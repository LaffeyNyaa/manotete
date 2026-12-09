#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/form.h"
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

constexpr float script_window_width = 880.0f;
constexpr float script_window_height = 620.0f;
constexpr float script_window_margin = 24.0f;

constexpr float script_list_share = 0.4f;
constexpr float script_pane_gap = 16.0f;
constexpr float script_row_gap = 4.0f;
constexpr float script_footer_gap = 16.0f;
constexpr float script_top_gap = 14.0f;

/** The width a scrolling list keeps clear of its rows for the engine's scroll
    bar, so neither a name nor its status ever sits under the thumb. */
constexpr float script_scrollbar_width = 10.0f;

constexpr int script_status_size = 14;

/** How often the window reads its entry list and the playing script again: a
    script's sync state changes as peers finish downloading, and a submitted
    action refreshes at once, so one read of the driver per frame is enough to
    keep the window current without rebuilding it while nothing moves. */
constexpr float script_refresh_interval = 0.25f;

constexpr float script_add_dialog_width = 480.0f;
constexpr float script_add_dialog_height = 188.0f;

constexpr float script_delete_dialog_width = 480.0f;
constexpr float script_delete_dialog_height = 200.0f;

/** The window box, shrunk on a small screen so its footer still fits. */
rect script_window_box(const frame_state &frame) {
    const float width =
        std::min(script_window_width, static_cast<float>(frame.dp_width) -
                                          script_window_margin * 2.0f);

    const float height =
        std::min(script_window_height, static_cast<float>(frame.dp_height) -
                                           script_window_margin * 2.0f);

    return {(static_cast<float>(frame.dp_width) - width) * 0.5f,
            (static_cast<float>(frame.dp_height) - height) * 0.5f, width,
            height};
}

rect script_dialog_box(const frame_state &frame, float width, float height) {
    const float fit_width = std::min(width, static_cast<float>(frame.dp_width) -
                                                script_window_margin * 2.0f);

    const float fit_height =
        std::min(height, static_cast<float>(frame.dp_height) -
                             script_window_margin * 2.0f);

    return {(static_cast<float>(frame.dp_width) - fit_width) * 0.5f,
            (static_cast<float>(frame.dp_height) - fit_height) * 0.5f,
            fit_width, fit_height};
}

/** Whether the panel is fully open and settled, so its controls may react. */
bool script_ready(const fade &panel, bool open) {
    return open && panel.current >= 1.0f && panel.target >= 1.0f;
}

/** The status one script row shows: whether every player already holds it. */
std::string_view script_status(const play::script_entry &entry,
                               std::string_view playing) {
    if (!playing.empty() && entry.name == playing) {
        return engine::i18n::tr(key::playScriptPlaying);
    }

    if (!entry.published) {
        return engine::i18n::tr(key::playScriptNotReady);
    }

    if (entry.synced) {
        return engine::i18n::tr(key::playScriptReady);
    }

    return engine::i18n::tr(key::playScriptSync);
}

/** The entry the left list marks as selected, or null while none is. */
const play::script_entry *
selected_script(const std::vector<play::script_entry> &entries,
                std::string_view name) {
    if (name.empty()) {
        return nullptr;
    }

    for (const play::script_entry &entry : entries) {
        if (entry.name == name) {
            return &entry;
        }
    }

    return nullptr;
}

/** Draws one selectable row with its status on the right, the way the game's
    lists paint a row, and reports the click. */
bool draw_script_row(frame_state &frame, const widget_id &id, const rect &box,
                     std::string_view name, std::string_view status,
                     bool enabled, bool selected, float opacity) {
    const bool pressed =
        draw_row_face(frame, id, box, enabled, selected, opacity);

    const engine::ui::color name_tint =
        (selected ? theme::on_accent : theme::body_text).scaled_alpha(opacity);

    const engine::ui::color status_tint =
        (selected ? theme::on_accent : theme::secondary).scaled_alpha(opacity);

    text_style name_style = engine::ui::make_text_style(
        theme::body_size, name_tint, text_align::Left, engine::ui::row_height);

    name_style.ellipsis = true;

    text_style status_style =
        engine::ui::make_text_style(script_status_size, status_tint,
                                    text_align::Right, engine::ui::row_height);

    status_style.ellipsis = true;

    const float status_width =
        std::min(box.w * 0.42f, frame.text->measure(status, status_style));

    const float padding = theme::stroke + 12.0f;

    frame.text->draw(
        *frame.draw, name,
        {box.x + padding, box.y, box.w - padding * 2.0f - status_width, box.h},

        name_style);

    frame.text->draw(
        *frame.draw, status,
        {box.right() - padding - status_width, box.y, status_width, box.h},

        status_style);

    return pressed;
}

/** Fills `view::script_library_options` from the host library, so the add
    dialog's dropdown has labels that outlive the pass queueing its panel. The
    dialog rebuilds the list when it opens, because the library cannot change
    while the room exists. */
void refresh_library_options(play_state &state, play::driver &driver) {
    std::vector<std::string> options = driver.script_library();

    if (!state.script_add_choice.empty() &&
        std::find(options.begin(), options.end(), state.script_add_choice) ==
            options.end()) {
        state.script_add_choice.clear();
    }

    state.script_library_options =
        std::make_shared<const std::vector<std::string>>(std::move(options));
}

/** The dropdown index of `choice`, zero when the library is empty. */
int library_choice_index(const play_state &state) {
    const std::vector<std::string> &options = *state.script_library_options;

    for (std::size_t index = 0; index < options.size(); ++index) {
        if (options[index] == state.script_add_choice) {
            return static_cast<int>(index);
        }
    }

    return 0;
}

/** Fills `view::script_teleport_options` with None plus the room map's scenes,
    once per opening of the window, because the room map cannot change while
    the room exists. */
void refresh_teleport_options(play_state &state, play::driver &driver) {
    std::vector<std::string> options;

    options.emplace_back(engine::i18n::tr(key::playScriptTeleportNone));

    const std::vector<std::string> scenes = driver.script_teleport_scenes();

    options.insert(options.end(), scenes.begin(), scenes.end());

    state.script_teleport_options =
        std::make_shared<const std::vector<std::string>>(std::move(options));

    const int last = static_cast<int>(scenes.size()) - 1;

    state.script_teleport = std::clamp(state.script_teleport, -1, last);
    state.script_teleport_built = true;
}

/** Reads the entry list and the playing script again, so the window never
    rebuilds them on every frame it draws. */
void refresh_script_entries(play_state &state, const play::driver &driver) {
    state.script_entries = driver.script_added();

    state.script_playing_name =
        driver.script_playing() ? driver.script_playing_name() : std::string{};

    /** The selection follows the room: a script removed after it was picked
        must not keep its details, and the first script of an empty selection
        opens without a click. */
    if (selected_script(state.script_entries, state.script_selected) ==
        nullptr) {
        state.script_selected.clear();

        if (!state.script_entries.empty()) {
            state.script_selected = state.script_entries.front().name;
        }
    }

    state.script_refresh_delay = script_refresh_interval;
    state.script_entries_valid = true;
}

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

} // namespace

void draw_play_script_window(core::state &game, frame_state &frame,
                             play_state &state, bool open) {
    const float opacity = std::clamp(state.script.current, 0.0f, 1.0f);

    if (opacity <= 0.0f) {
        return;
    }

    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || !driver->script_available()) {
        return;
    }

    const bool ready = script_ready(state.script, open);

    /** A dialog still fading out covers the window, so its controls stay dead
        until the popup is really gone. */
    const bool modal_open =
        state.script_add.current > 0.0f || state.script_delete.current > 0.0f;

    std::optional<input_block> guard;

    if (!ready || modal_open) {
        guard.emplace(frame);
    }

    engine::ui::modal_backdrop(frame, opacity);

    const rect box = script_window_box(frame);

    const rect area = dialog_panel(
        frame, box, engine::i18n::tr(key::playScriptTitle), opacity);

    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{area.x, footer_y, area.w, theme::modal_footer_height};

    const float body_top = area.y + script_top_gap;

    const rect body{area.x, body_top, area.w,
                    footer.y - script_footer_gap - body_top};

    const float list_width = body.w * script_list_share;

    const float buttons_y = body.bottom() - engine::ui::row_height;

    const rect list_box{body.x, body.y, list_width,
                        buttons_y - script_footer_gap - body.y};

    const rect pane{list_box.right() + script_pane_gap, body.y,
                    body.right() - list_box.right() - script_pane_gap, body.h};

    if (!state.script_teleport_built) {
        refresh_teleport_options(state, *driver);
    }

    /** The window stays open for a whole playback, so it reads the room on an
        interval instead of rebuilding its list every frame; the first frame
        after opening reads it at once. */
    state.script_refresh_delay -= frame.dt;

    if (!state.script_entries_valid || state.script_refresh_delay <= 0.0f) {
        refresh_script_entries(state, *driver);
    }

    if (!open) {
        state.script_teleport_built = false;
        state.script_entries_valid = false;
    }

    const std::vector<play::script_entry> &entries = state.script_entries;

    const std::string &playing = state.script_playing_name;

    const play::script_entry *selected =
        selected_script(entries, state.script_selected);

    draw_pane_face(frame, list_box, opacity);

    const rect list_inner = list_box.inset(bots_text_padding);

    label(frame, {list_inner.x, list_inner.y, list_inner.w, section_height},

          engine::i18n::tr(key::playScriptAdded), theme::body_size,
          theme::secondary.scaled_alpha(opacity), text_align::Left);

    const rect list_rows{
        list_inner.x, list_inner.y + section_height + row_gap, list_inner.w,
        list_inner.bottom() - section_height - row_gap - list_inner.y};

    const float stride = engine::ui::row_height + script_row_gap;

    const float list_content = stride * static_cast<float>(entries.size());

    const float row_width = list_rows.w - script_scrollbar_width;

    const widget_id list_scroll = widget_key("play-script-scroll");

    const float offset =
        engine::ui::scroll_area(frame, list_scroll, list_rows, list_content);

    float y = list_rows.y - offset;

    for (const play::script_entry &entry : entries) {
        const rect row_box{list_rows.x, y, row_width, engine::ui::row_height};

        const bool chosen = entry.name == state.script_selected;

        if (draw_script_row(frame, widget_key("play-script-row", entry.name),
                            row_box, entry.name, script_status(entry, playing),
                            ready, chosen, opacity) &&
            ready) {
            state.script_selected = entry.name;
            state.script_delete_open = false;
        }

        y += stride;
    }

    if (entries.empty()) {
        text_style empty_style = engine::ui::make_text_style(
            theme::body_size, theme::secondary.scaled_alpha(opacity),
            text_align::Center, engine::ui::row_height);

        frame.text->draw(*frame.draw, engine::i18n::tr(key::playScriptEmpty),
                         list_rows, empty_style);
    }

    engine::ui::scroll_area_end(frame, list_scroll, list_rows, list_content,
                                offset, opacity);

    const std::string_view add_label = engine::i18n::tr(key::commonAdd);

    const rect add_box = button_box(frame, {list_box.x, buttons_y}, add_label,
                                    theme::body_size, engine::ui::row_height);

    button_style add_style;
    add_style.alpha = opacity;
    add_style.disabled = !playing.empty();

    if (engine::ui::button(frame, widget_key("play-script-add"), add_box,
                           add_label, add_style) &&
        ready && playing.empty()) {
        state.script_library_options.reset();
        state.script_dropdown_open = false;
        state.script_add_open = true;
    }

    const std::string_view delete_label = engine::i18n::tr(key::commonDelete);

    const rect delete_box =
        button_box(frame, {add_box.right() + script_row_gap, buttons_y},

                   delete_label, theme::body_size, engine::ui::row_height);

    button_style delete_style;
    delete_style.alpha = opacity;
    delete_style.disabled = selected == nullptr || !playing.empty();

    if (engine::ui::button(frame, widget_key("play-script-delete"), delete_box,
                           delete_label, delete_style) &&
        ready && selected != nullptr && playing.empty()) {
        state.script_delete_open = true;
    }

    draw_pane_face(frame, pane, opacity);

    const rect pane_inner = pane.inset(bots_text_padding);

    label(frame, {pane_inner.x, pane_inner.y, pane_inner.w, section_height},

          engine::i18n::tr(key::playScriptDetails), theme::body_size,
          theme::secondary.scaled_alpha(opacity), text_align::Left);

    const rect pane_body{
        pane_inner.x, pane_inner.y + section_height + row_gap, pane_inner.w,
        pane_inner.bottom() - section_height - row_gap - pane_inner.y};

    const float action_height = 56.0f;

    const rect action_box{pane_body.x, pane_body.bottom() - action_height,
                          pane_body.w, action_height};

    const rect details{pane_body.x, pane_body.y, pane_body.w,
                       action_box.y - script_pane_gap - pane_body.y};

    float details_y = details.y;

    text_style name_style = engine::ui::make_text_style(
        theme::section_size,
        (selected != nullptr ? theme::body_text : theme::secondary)
            .scaled_alpha(opacity),
        text_align::Left, section_height, engine::ui::font_face::Title);

    name_style.ellipsis = true;

    const std::string_view shown_name =
        selected != nullptr ? std::string_view(selected->name)
                            : engine::i18n::tr(key::playScriptEmpty);

    frame.text->draw(*frame.draw, shown_name,
                     {details.x, details_y, details.w, section_height},

                     name_style);

    details_y += section_height + script_row_gap;

    if (selected != nullptr) {
        const std::string_view counts = script_counts(state, *selected);

        text_style counts_style = engine::ui::make_text_style(
            theme::body_size, theme::secondary.scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        frame.text->draw(
            *frame.draw, counts,
            {details.x, details_y, details.w, engine::ui::row_height},

            counts_style);

        details_y += engine::ui::row_height + script_row_gap;

        const std::string_view status = script_status(*selected, playing);

        const engine::ui::color status_tint =
            playing.empty() && selected->synced && selected->published
                ? theme::accent
                : theme::secondary;

        text_style status_style = engine::ui::make_text_style(
            script_status_size, status_tint.scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        frame.text->draw(
            *frame.draw, status,
            {details.x, details_y, details.w, engine::ui::row_height},

            status_style);

        details_y += engine::ui::row_height + script_pane_gap;
    }

    /** The teleport label names a whole sentence in both languages, so it takes
        a line of its own instead of sharing one with the dropdown and standing
        clipped under it. */
    field_label(frame,
                {details.x, details_y, details.w, engine::ui::row_height},

                engine::i18n::tr(key::playScriptTeleport), opacity);

    details_y += engine::ui::row_height;

    const rect teleport_control{details.x, details_y, details.w,
                                engine::ui::row_height};

    details_y += engine::ui::row_height;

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
        state.script_teleport_options, teleport_dropdown.selected,
        teleport_dropdown.open, opacity);

    state.script_teleport_dropdown_open = teleport_dropdown.open;

    if (teleport_picked >= 0 && teleport_enabled) {
        state.script_teleport = teleport_picked - 1;
    }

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

    if (engine::ui::button(frame, widget_key("play-script-action"), action_box,
                           action_label, action_style) &&
        ready) {
        state.script_refresh_delay = 0.0f;

        if (!playing.empty()) {
            driver->submit_script_stop();
        } else if (playable) {
            driver->submit_script_play(state.script_selected,
                                       state.script_teleport);
        }
    }

    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box =
        button_box(frame, {footer.x, footer.y}, close_label, theme::body_size,

                   theme::modal_footer_height);

    button_style close_style;
    close_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("play-script-close"), close_box,
                           close_label, close_style) &&
        ready) {
        state.script_open = false;
        state.script_dropdown_open = false;
        state.script_teleport_dropdown_open = false;
    }
}

void draw_script_add_modal(core::state &game, frame_state &frame,
                           play_state &state, bool open) {
    const float opacity = std::clamp(state.script_add.current, 0.0f, 1.0f);

    if (opacity <= 0.0f) {
        return;
    }

    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || !driver->script_available()) {
        return;
    }

    const bool ready = script_ready(state.script_add, open);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    engine::ui::modal_backdrop(frame, opacity);

    const rect box = script_dialog_box(frame, script_add_dialog_width,
                                       script_add_dialog_height);

    const rect area = dialog_panel(
        frame, box, engine::i18n::tr(key::playScriptAddTitle), opacity);

    /** Rebuilt here rather than every frame: the dialog opens from a click, and
        the host library cannot change while the room exists. */
    if (!state.script_library_options) {
        refresh_library_options(state, *driver);
    }

    const std::vector<std::string> &library_options =
        *state.script_library_options;

    if (!library_options.empty()) {
        const int index = library_choice_index(state);

        if (state.script_add_choice.empty()) {
            state.script_add_choice =
                library_options[static_cast<std::size_t>(index)];
        }
    }

    const rect dropdown_row{area.x, area.y, area.w, engine::ui::row_height};

    dropdown_state dropdown;

    dropdown.open = state.script_dropdown_open;

    dropdown.selected = library_choice_index(state);

    if (!library_options.empty()) {
        engine::ui::dropdown_button(
            frame, widget_key("play-script-library"), dropdown_row,
            library_options[static_cast<std::size_t>(
                std::clamp(dropdown.selected, 0,
                           static_cast<int>(library_options.size()) - 1))],
            dropdown.open, ready, opacity);

        const int picked =
            dropdown_animated(frame, widget_key("play-script-library"),
                              dropdown_row, state.script_library_options,
                              dropdown.selected, dropdown.open, opacity);

        if (picked >= 0) {
            state.script_add_choice =
                library_options[static_cast<std::size_t>(picked)];
        }
    } else {
        text_style empty_style = engine::ui::make_text_style(
            theme::body_size, theme::secondary.scaled_alpha(opacity),
            text_align::Left, engine::ui::row_height);

        frame.text->draw(*frame.draw,
                         engine::i18n::tr(key::playScriptLibraryEmpty),
                         dropdown_row, empty_style);
    }

    state.script_dropdown_open = dropdown.open;

    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{area.x, footer_y, area.w, theme::modal_footer_height};

    const bool addable =
        !state.script_add_choice.empty() && !library_options.empty();

    const dialog_action action =
        dialog_footer(frame, footer, engine::i18n::tr(key::commonConfirm),
                      engine::i18n::tr(key::commonCancel), true, addable,
                      opacity, widget_key("play-script-add-confirm"),
                      widget_key("play-script-add-cancel"));

    const bool confirmed =
        dialog_confirmed(frame, action == dialog_action::Confirm);

    const bool cancelled =
        dialog_cancelled(frame, action == dialog_action::Cancel);

    if (cancelled) {
        state.script_add_open = false;
        state.script_add_choice.clear();
        state.script_dropdown_open = false;
        state.script_library_options.reset();
    } else if (confirmed && ready && addable) {
        driver->submit_script_add(state.script_add_choice);

        state.script_selected = state.script_add_choice;
        state.script_add_open = false;
        state.script_dropdown_open = false;
        state.script_library_options.reset();
        state.script_refresh_delay = 0.0f;
    }
}

void draw_script_delete_modal(core::state &game, frame_state &frame,
                              play_state &state, bool open) {
    const float opacity = std::clamp(state.script_delete.current, 0.0f, 1.0f);

    if (opacity <= 0.0f) {
        return;
    }

    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || !driver->script_available()) {
        return;
    }

    const bool ready = script_ready(state.script_delete, open);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    engine::ui::modal_backdrop(frame, opacity);

    const rect box = script_dialog_box(frame, script_delete_dialog_width,
                                       script_delete_dialog_height);

    const rect area = dialog_panel(
        frame, box, engine::i18n::tr(key::playScriptDeleteTitle), opacity);

    text_style question_style = engine::ui::make_text_style(
        theme::body_size, theme::body_text.scaled_alpha(opacity),
        text_align::Left, 0.0f);

    question_style.wrap = true;

    const std::string_view question =
        engine::i18n::tr(key::playScriptDeleteConfirm);

    const float question_height =
        frame.text->measure_height(question, question_style, area.w);

    frame.text->draw(*frame.draw, question,
                     {area.x, area.y, area.w, question_height},

                     question_style);

    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{area.x, footer_y, area.w, theme::modal_footer_height};

    const bool removable = !state.script_selected.empty();

    const dialog_action action =
        dialog_footer(frame, footer, engine::i18n::tr(key::commonDelete),
                      engine::i18n::tr(key::commonCancel), false, removable,
                      opacity, widget_key("play-script-delete-confirm"),
                      widget_key("play-script-delete-cancel"));

    const bool cancelled =
        dialog_cancelled(frame, action == dialog_action::Cancel);

    if (cancelled) {
        state.script_delete_open = false;
    } else if (action == dialog_action::Confirm && ready && removable) {
        driver->submit_script_remove(state.script_selected);

        state.script_selected.clear();
        state.script_delete_open = false;
        state.script_refresh_delay = 0.0f;
    }
}

} // namespace manotete::game::ui
