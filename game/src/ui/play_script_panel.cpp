#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_script_panel_internal.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/// The add and delete dialog sources live in play_script_dialogs.cpp, so the
/// readiness check the window and its dialogs share keeps one definition.
bool script_ready(const fade &panel, bool open);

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

constexpr float script_window_width = 880.0F;
constexpr float script_window_height = 620.0F;
constexpr float script_window_margin = 24.0F;

constexpr float script_list_share = 0.4F;
constexpr float script_footer_gap = 16.0F;
constexpr float script_top_gap = 14.0F;

/// How often the window reads its entry list and the playing script again: a
/// script's sync state changes as peers finish downloading, and a submitted
/// action refreshes at once, so one read of the driver per frame is enough to
/// keep the window current without rebuilding it while nothing moves.
constexpr float script_refresh_interval = 0.25F;

/// The columns the window lays out inside its dialog area; they all follow from
/// that area, so one place decides where the panes and the footer sit.
struct script_window_boxes {
    rect list_box;
    rect pane;
    rect footer;
    float buttons_y = 0.0F;
};

script_window_boxes script_boxes_for(const rect &area) {
    const float footer_y = area.y + area.h - theme::modal_footer_height;

    const rect footer{
        .x = area.x,
        .y = footer_y,
        .w = area.w,
        .h = theme::modal_footer_height,
    };

    const float body_top = area.y + script_top_gap;

    const rect body{
        .x = area.x,
        .y = body_top,
        .w = area.w,
        .h = footer.y - script_footer_gap - body_top,
    };

    const float list_width = body.w * script_list_share;

    const float buttons_y = body.bottom() - engine::ui::row_height;

    const rect list_box{
        .x = body.x,
        .y = body.y,
        .w = list_width,
        .h = buttons_y - script_footer_gap - body.y,
    };

    const rect pane{
        .x = list_box.right() + script_pane_gap,
        .y = body.y,
        .w = body.right() - list_box.right() - script_pane_gap,
        .h = body.h,
    };

    return {
        .list_box = list_box,
        .pane = pane,
        .footer = footer,
        .buttons_y = buttons_y,
    };
}

/// The entry the left list marks as selected, or null while none is.
const play::script_entry *
selected_script(const std::vector<play::script_entry> &entries,
                std::string_view name) {
    if (name.empty()) {
        return nullptr;
    }

    const auto found =
        std::ranges::find_if(entries, [name](const play::script_entry &entry) {
            return entry.name == name;
        });

    return found == entries.end() ? nullptr : &*found;
}

/// The texts of one selectable script row, bundled so a name can never be
/// drawn in the status slot.
struct script_row_texts {
    std::string_view name;
    std::string_view status;
};

/// Draws one selectable row with its status on the right, the way the game's
/// lists paint a row, and reports the click.
bool draw_script_row(frame_state &frame, const widget_id &id, const rect &box,
                     const script_row_texts &texts, bool enabled, bool selected,
                     float opacity) {
    const std::string_view name = texts.name;
    const std::string_view status = texts.status;

    const bool pressed =
        draw_row_face(frame, id, box, enabled, selected, opacity);

    const float blend = frame.state(id).select;

    const engine::ui::color name_tint =
        engine::ui::mix(theme::body_text, theme::body_text_hover, blend)
            .scaled_alpha(opacity);

    const engine::ui::color status_tint =
        engine::ui::mix(theme::secondary, theme::body_text, blend)
            .scaled_alpha(opacity);

    text_style name_style = engine::ui::make_text_style(
        theme::body_size, name_tint, text_align::Left, engine::ui::row_height);

    name_style.ellipsis = true;

    text_style status_style =
        engine::ui::make_text_style(script_status_size, status_tint,
                                    text_align::Right, engine::ui::row_height);

    status_style.ellipsis = true;

    const float status_width =
        std::min(box.w * 0.42F, frame.text->measure(status, status_style));

    const float padding = theme::stroke + 12.0F;

    frame.text->draw(*frame.draw, name,
                     {
                         .x = box.x + padding,
                         .y = box.y,
                         .w = box.w - (padding * 2.0F) - status_width,
                         .h = box.h,
                     },
                     name_style);

    frame.text->draw(*frame.draw, status,
                     {
                         .x = box.right() - padding - status_width,
                         .y = box.y,
                         .w = status_width,
                         .h = box.h,
                     },
                     status_style);

    return pressed;
}

/// Fills `view::script_teleport_options` with None plus the room map's scenes,
/// once per opening of the window, because the room map cannot change while
/// the room exists.
void refresh_teleport_options(play_state &state, play::driver &driver) {
    std::vector<std::string> options;

    options.emplace_back(engine::i18n::tr(key::playScriptTeleportNone));

    const std::vector<std::string> scenes = driver.script_teleport_scenes();

    options.insert(options.end(), scenes.begin(), scenes.end());

    state.script_teleport_options =
        std::make_shared<const std::vector<std::string>>(std::move(options));

    const int last = static_cast<int>(scenes.size()) - 1;

    if (last < 0) {
        state.script_teleport = std::nullopt;
    } else if (state.script_teleport.value_or(0) > last) {
        state.script_teleport = last;
    }

    state.script_teleport_built = true;
}

/// Reads the entry list and the playing script again, so the window never
/// rebuilds them on every frame it draws.
void refresh_script_entries(play_state &state, const play::driver &driver) {
    state.script_entries = driver.script_added();

    state.script_playing_name =
        driver.script_playing() ? driver.script_playing_name() : std::string{};

    // The selection follows the room: a script removed after it was picked
    // must not keep its details, and the first script of an empty selection
    // opens without a click.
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

/// The scroll offset, row pitch and content height of a virtual list, bundled
/// because adjacent floats can be passed the wrong way round without any type
/// error.
struct scroll_geometry {
    float offset = 0.0F;
    float stride = 0.0F;

    /// The rows' total height, so a row knows whether the region it sits in
    /// actually scrolls and has to keep clear of the bar.
    float content = 0.0F;
};

/// The rows of the left list plus its empty hint, drawn at the scroll offset
/// the region resolved this frame.
void draw_script_entries(frame_state &frame, play_state &state,
                         const rect &list_rows, const scroll_geometry &geometry,
                         bool ready, float opacity) {
    // The band the bar owns comes off the rows only while the list scrolls: a
    // script library of two entries spends the whole width on their names.
    const float row_width = engine::ui::widget_detail::scroll_content_width(
        list_rows, geometry.content);

    float y = list_rows.y - geometry.offset;

    for (const play::script_entry &entry : state.script_entries) {
        const rect row_box{
            .x = list_rows.x,
            .y = y,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        const bool chosen = entry.name == state.script_selected;

        if (draw_script_row(
                frame,
                widget_key({.prefix = "play-script-row", .suffix = entry.name}),
                row_box,
                {
                    .name = entry.name,
                    .status = script_status(entry, state.script_playing_name),
                },
                ready, chosen, opacity) &&
            ready) {
            state.script_selected = entry.name;
            state.script_delete_open = false;
        }

        y += geometry.stride;
    }

    if (state.script_entries.empty()) {
        text_style empty_style = engine::ui::make_text_style(
            theme::body_size, theme::secondary.scaled_alpha(opacity),
            text_align::Center, engine::ui::row_height);

        frame.text->draw(*frame.draw, engine::i18n::tr(key::playScriptEmpty),
                         list_rows, empty_style);
    }
}

/// The add and delete buttons under the left list; both stay dead while a
/// playback is running because the added set cannot change then.
void draw_script_list_buttons(frame_state &frame, play_state &state,
                              const rect &list_box, float buttons_y,
                              const play::script_entry *selected,
                              std::string_view playing, bool ready,
                              float opacity) {
    const std::string_view add_label = engine::i18n::tr(key::commonAdd);

    const rect add_box = button_box(
        frame, {.x = list_box.x, .y = buttons_y}, add_label,
        {.size = theme::body_size, .height = engine::ui::row_height});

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

    const rect delete_box = button_box(
        frame, {.x = add_box.right() + script_row_gap, .y = buttons_y},
        delete_label,
        {.size = theme::body_size, .height = engine::ui::row_height});

    button_style delete_style;
    delete_style.alpha = opacity;
    delete_style.disabled = selected == nullptr || !playing.empty();

    if (engine::ui::button(frame, widget_key("play-script-delete"), delete_box,
                           delete_label, delete_style) &&
        ready && selected != nullptr && playing.empty()) {
        state.script_delete_open = true;
    }
}

/// The left pane: the added scripts with their status, and the two buttons that
/// change the added set.
void draw_script_list_pane(frame_state &frame, play_state &state,
                           const script_window_boxes &boxes,
                           const play::script_entry *selected, bool ready,
                           float opacity) {
    draw_pane_face(frame, boxes.list_box, opacity);

    const rect list_inner = boxes.list_box.inset(bots_text_padding);

    label(frame,
          {
              .x = list_inner.x,
              .y = list_inner.y,
              .w = list_inner.w,
              .h = section_height,
          },
          engine::i18n::tr(key::playScriptAdded), theme::body_size,
          theme::secondary.scaled_alpha(opacity), text_align::Left);

    const rect list_rows{
        .x = list_inner.x,
        .y = list_inner.y + section_height + row_gap,
        .w = list_inner.w,
        .h = list_inner.bottom() - section_height - row_gap - list_inner.y,
    };

    const float stride = engine::ui::row_height + script_row_gap;

    const float list_content =
        stride * static_cast<float>(state.script_entries.size());

    const widget_id list_scroll = widget_key("play-script-scroll");

    const float offset =
        engine::ui::scroll_area(frame, list_scroll, list_rows, list_content);

    draw_script_entries(frame, state, list_rows,
                        {
                            .offset = offset,
                            .stride = stride,
                            .content = list_content,
                        },
                        ready, opacity);

    engine::ui::scroll_area_end(
        frame, list_scroll, list_rows,
        {.content_height = list_content, .offset = offset}, opacity);

    draw_script_list_buttons(frame, state, boxes.list_box, boxes.buttons_y,
                             selected, state.script_playing_name, ready,
                             opacity);
}

/// The footer's close control, which drops the window only once the outgoing
/// fades settled.
void draw_script_close_button(frame_state &frame, play_state &state,
                              const rect &footer, bool ready, float opacity) {
    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box = button_box(
        frame, {.x = footer.x, .y = footer.y}, close_label,
        {.size = theme::body_size, .height = theme::modal_footer_height});

    const float feedback_x = close_box.right() + script_footer_gap;
    const float feedback_width = footer.right() - feedback_x;

    if (!state.script_feedback.empty() && feedback_width > 0.0F) {
        text_style feedback_style = engine::ui::make_text_style(
            theme::body_size, theme::error.scaled_alpha(opacity),
            text_align::Left, theme::modal_footer_height);

        feedback_style.ellipsis = true;

        frame.text->draw(*frame.draw, state.script_feedback,
                         {
                             .x = feedback_x,
                             .y = footer.y,
                             .w = feedback_width,
                             .h = footer.h,
                         },
                         feedback_style);
    }

    button_style close_style;
    close_style.alpha = opacity;

    if (!engine::ui::button(frame, widget_key("play-script-close"), close_box,
                            close_label, close_style)) {
        return;
    }

    if (!ready) {
        return;
    }

    state.script_open = false;
    state.script_dropdown_open = false;
    state.script_teleport_dropdown_open = false;
}
} // namespace

/// The status one script row shows: whether every player already holds it.
std::string_view script_status(const play::script_entry &entry,
                               std::string_view playing) {
    if (!playing.empty() && entry.name == playing) {
        return engine::i18n::tr(engine::i18n::key::playScriptPlaying);
    }

    if (entry.uploading) {
        return engine::i18n::tr(engine::i18n::key::playScriptUploading);
    }

    if (!entry.published) {
        return engine::i18n::tr(engine::i18n::key::playScriptNotReady);
    }

    if (entry.synced) {
        return engine::i18n::tr(engine::i18n::key::playScriptReady);
    }

    return engine::i18n::tr(engine::i18n::key::playScriptSync);
}

void draw_play_script_window(core::state &game, frame_state &frame,
                             play_state &state, bool open) {
    const float opacity = engine::ui::modal_alpha(state.script.current);

    if (opacity <= 0.0F) {
        return;
    }

    play::driver *driver = core::active_play_driver(game);

    if (driver == nullptr || !driver->script_available()) {
        return;
    }

    const bool ready = script_ready(state.script, open);

    // A dialog still fading out covers the window, so its controls stay dead
    // until the popup is really gone.
    const bool modal_open =
        state.script_add.visible() || state.script_delete.visible();

    const dialog_window shell{frame,
                              {
                                  .width = script_window_width,
                                  .height = script_window_height,
                                  .margin = script_window_margin,
                              },
                              engine::i18n::tr(key::playScriptTitle),
                              opacity,
                              ready && !modal_open};

    const rect area = shell.content();

    const script_window_boxes boxes = script_boxes_for(area);

    if (!state.script_teleport_built) {
        refresh_teleport_options(state, *driver);
    }

    // The window stays open for a whole playback, so it reads the room on an
    // interval instead of rebuilding its list every frame; the first frame
    // after opening reads it at once.
    state.script_refresh_delay -= frame.dt;

    if (!state.script_entries_valid || state.script_refresh_delay <= 0.0F) {
        refresh_script_entries(state, *driver);
    }

    if (open) {
        const std::uint64_t feedback_generation =
            driver->script_feedback_generation();

        if (state.script_feedback_seen != feedback_generation) {
            state.script_feedback_seen = feedback_generation;
            state.script_feedback = driver->script_feedback_text();
        }
    }

    if (!open) {
        state.script_teleport_built = false;
        state.script_entries_valid = false;
        state.script_feedback_seen = driver->script_feedback_generation();
        state.script_feedback.clear();
    }

    const play::script_entry *selected =
        selected_script(state.script_entries, state.script_selected);

    draw_script_list_pane(frame, state, boxes, selected, ready, opacity);

    draw_script_details_pane(frame, state, driver, boxes.pane, selected,
                             state.script_playing_name, ready, opacity);

    draw_script_close_button(frame, state, boxes.footer, ready, opacity);
}
} // namespace manotete::game::ui
