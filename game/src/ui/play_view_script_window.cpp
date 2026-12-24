#include <algorithm>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/play_layout.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_script_panel_internal.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/// The add and delete dialog sources live in play_script_dialogs.cpp, so the
/// @param panel Read-only fade borrowed for the call.
/// @param open True while the dialog or overlay is open.
/// @return True when the operation succeeded; false on refusal or failure.

/// readiness check the window and its dialogs share keeps one definition.
bool script_ready(const fade &panel, bool open);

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
constexpr float script_window_width = 880.0F;
constexpr float script_window_height = 620.0F;
constexpr float script_window_margin = 24.0F;
constexpr float script_list_share = 0.4F;
constexpr float script_footer_gap = 16.0F;
constexpr float script_top_gap = 14.0F;

/// The columns the window lays out inside its dialog area; they all follow from
/// that area, so one place decides where the panes and the footer sit.
/// @param area Screen rectangle in logical pixels.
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
/// @param entries Caller-owned list of entries to inspect or extend.
/// @param name Borrowed display or entity name; caller keeps ownership.
/// @return Borrowed result, or nullptr when none is available.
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
struct play_view_script_window_local {
    static bool draw_script_row(frame &frame, const widget_id &id,
                                const rect &box, const script_row_texts &texts,
                                bool enabled, bool selected, float opacity);
};

bool play_view_script_window_local::draw_script_row(
    frame &frame, const widget_id &id, const rect &box,
    const script_row_texts &texts, bool enabled, bool selected, float opacity) {
    const std::string_view name = texts.name;
    const std::string_view status = texts.status;

    const bool pressed = play_shared_helpers::draw_row_face(
        frame, id, box, enabled, selected, opacity);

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

    const float status_width = std::min(
        box.w * 0.42F, frame.surfaces().text().measure(status, status_style));

    const float padding = theme::stroke + 12.0F;

    frame.surfaces().text().draw(
        frame.surfaces().draw(), name,
        {
            .x = box.x + padding,
            .y = box.y,
            .w = box.w - (padding * 2.0F) - status_width,
            .h = box.h,
        },
        name_style);

    frame.surfaces().text().draw(frame.surfaces().draw(), status,
                                 {
                                     .x = box.right() - padding - status_width,
                                     .y = box.y,
                                     .w = status_width,
                                     .h = box.h,
                                 },
                                 status_style);

    return pressed;
}
} // namespace

/// The rows of the left list plus its empty hint, drawn at the scroll offset
/// the region resolved this frame.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param list_rows Read-only rect borrowed for the call.
/// @param geometry Read-only scroll_geometry borrowed for the call.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_script_entries(frame &frame, const rect &list_rows,
                                    const scroll_geometry &geometry, bool ready,
                                    float opacity) {
    play_view &state = *this;

    // The band the bar owns comes off the rows only while the list scrolls: a
    // script library of two entries spends the whole width on their names.
    const float row_width = engine::ui::widget_detail::scroll_content_width(
        list_rows, geometry.content);

    float y = list_rows.y - geometry.offset;

    for (const play::script_entry &entry : state.script_entries()) {
        const rect row_box{
            .x = list_rows.x,
            .y = y,
            .w = row_width,
            .h = engine::ui::row_height,
        };

        const bool chosen = entry.name == state.script_selected();

        if (play_view_script_window_local::draw_script_row(
                frame,
                widget_key({.prefix = "play-script-row", .suffix = entry.name}),
                row_box,
                {
                    .name = entry.name,
                    .status = script_status(entry, state.script_playing_name()),
                },
                ready, chosen, opacity) &&
            ready) {
            state.script_selected() = entry.name;
            state.script_delete_open() = false;
        }

        y += geometry.stride;
    }

    if (state.script_entries().empty()) {
        text_style empty_style = engine::ui::make_text_style(
            theme::body_size, theme::secondary.scaled_alpha(opacity),
            text_align::Center, engine::ui::row_height);

        frame.surfaces().text().draw(frame.surfaces().draw(),
                                     engine::i18n::tr(key::playScriptEmpty),
                                     list_rows, empty_style);
    }
}

/// The add and delete buttons under the left list; both stay dead while a
/// playback is running because the added set cannot change then.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param list_box Bounding rectangle of the scrolling list.
/// @param buttons_y Scalar value in buttons y, in the units of the surrounding
/// layout.
/// @param selected True when the row or option currently has selection.
/// @param playing True while playback or a recording is active.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
void play_view::draw_script_list_buttons(frame &frame, const rect &list_box,
                                         float buttons_y,
                                         const play::script_entry *selected,
                                         std::string_view playing, bool ready,
                                         float opacity) {
    play_view &state = *this;
    const std::string_view add_label = engine::i18n::tr(key::commonAdd);

    const rect add_box = button_box(
        frame, {.x = list_box.x, .y = buttons_y}, add_label,
        {.size = theme::body_size, .height = engine::ui::row_height});

    button_style add_style;
    add_style.alpha = opacity;
    add_style.disabled = !playing.empty();

    if (frame.buttons().button(widget_key("play-script-add"), add_box,
                               add_label, add_style) &&
        ready && playing.empty()) {
        state.script_library_options().reset();
        state.script_dropdown_open() = false;
        state.script_add_open() = true;
    }

    const std::string_view delete_label = engine::i18n::tr(key::commonDelete);

    const rect delete_box = button_box(
        frame, {.x = add_box.right() + script_row_gap, .y = buttons_y},
        delete_label,
        {.size = theme::body_size, .height = engine::ui::row_height});

    button_style delete_style;
    delete_style.alpha = opacity;
    delete_style.disabled = selected == nullptr || !playing.empty();

    if (frame.buttons().button(widget_key("play-script-delete"), delete_box,
                               delete_label, delete_style) &&
        ready && selected != nullptr && playing.empty()) {
        state.script_delete_open() = true;
    }
}

/// The left pane: the added scripts with their status, and the two buttons that
/// change the added set.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param boxes Read-only script_window_boxes borrowed for the call.
/// @param selected True when the row or option currently has selection.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_script_list_pane(frame &frame,
                                      const script_window_boxes &boxes,
                                      const play::script_entry *selected,
                                      bool ready, float opacity) {
    play_view &state = *this;
    play_shared_helpers::draw_pane_face(frame, boxes.list_box, opacity);

    const rect list_inner = boxes.list_box.inset(bots_text_padding);

    screen_helpers::label(
        frame,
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
        stride * static_cast<float>(state.script_entries().size());

    const widget_id list_scroll = widget_key("play-script-scroll");

    const float offset =
        frame.scrolling().scroll_area(list_scroll, list_rows, list_content);

    state.draw_script_entries(frame, list_rows,
                              {
                                  .offset = offset,
                                  .stride = stride,
                                  .content = list_content,
                              },
                              ready, opacity);

    frame.scrolling().scroll_area_end(
        list_scroll, list_rows,
        {.content_height = list_content, .offset = offset}, opacity);

    state.draw_script_list_buttons(frame, boxes.list_box, boxes.buttons_y,
                                   selected, state.script_playing_name(), ready,
                                   opacity);
}

/// The footer's close control, which drops the window only once the outgoing
/// fades settled.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param footer Footer rectangle or button identifiers of the dialog.
/// @param ready True when the action is enabled and acknowledged.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_script_close_button(frame &frame, const rect &footer,
                                         bool ready, float opacity) {
    play_view &state = *this;
    const std::string_view close_label = engine::i18n::tr(key::commonClose);

    const rect close_box = button_box(
        frame, {.x = footer.x, .y = footer.y}, close_label,
        {.size = theme::body_size, .height = theme::modal_footer_height});

    const float feedback_x = close_box.right() + script_footer_gap;
    const float feedback_width = footer.right() - feedback_x;

    if (!state.script_feedback().empty() && feedback_width > 0.0F) {
        text_style feedback_style = engine::ui::make_text_style(
            theme::body_size, theme::error.scaled_alpha(opacity),
            text_align::Left, theme::modal_footer_height);

        feedback_style.ellipsis = true;

        frame.surfaces().text().draw(frame.surfaces().draw(),
                                     state.script_feedback(),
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

    if (!frame.buttons().button(widget_key("play-script-close"), close_box,
                                close_label, close_style)) {
        return;
    }

    if (!ready) {
        return;
    }

    state.script_open() = false;
    state.script_dropdown_open() = false;
    state.script_teleport_dropdown_open() = false;
}

/// The status one script row shows: whether every player already holds it.
/// @param entry Single element of the caller's collection, read only.
/// @param playing True while playback or a recording is active.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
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

void play_view::draw_play_script_window(core::game &game, frame &frame,
                                        bool open) {
    play_view &state = *this;
    const float opacity = engine::ui::modal_alpha(state.script().current);

    if (opacity <= 0.0F) {
        return;
    }

    play::driver *active = game.active_play_driver();

    play::room_driver *driver =
        active != nullptr ? active->as_room_driver() : nullptr;

    if (driver == nullptr || !driver->script_available()) {
        return;
    }

    const bool ready = script_ready(state.script(), open);

    // A dialog still fading out covers the window, so its controls stay dead
    // until the popup is really gone.
    const bool modal_open =
        state.script_add().visible() || state.script_delete().visible();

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

    if (!state.script_teleport_built()) {
        state.script_panel().refresh_teleport_options(*driver);
    }

    // The window stays open for a whole playback, so it reads the room on an
    // interval instead of rebuilding its list every frame; the first frame
    // after opening reads it at once.
    state.script_refresh_delay() -= frame.metrics().dt();

    if (!state.script_entries_valid() || state.script_refresh_delay() <= 0.0F) {
        state.script_panel().refresh_script_entries(*driver);
    }

    if (open) {
        const std::uint64_t feedback_generation =
            driver->script_feedback_generation();

        if (state.script_feedback_seen() != feedback_generation) {
            state.script_feedback_seen() = feedback_generation;
            state.script_feedback() = driver->script_feedback_text();
        }
    }

    if (!open) {
        state.script_teleport_built() = false;
        state.script_entries_valid() = false;
        state.script_feedback_seen() = driver->script_feedback_generation();
        state.script_feedback().clear();
    }

    const play::script_entry *selected =
        selected_script(state.script_entries(), state.script_selected());

    state.draw_script_list_pane(frame, boxes, selected, ready, opacity);

    state.draw_script_details_pane(frame, driver, boxes.pane, selected,
                                   state.script_playing_name(), ready, opacity);

    state.draw_script_close_button(frame, boxes.footer, ready, opacity);
}
} // namespace manotete::game::ui
