#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_area_mapping.h"
#include "manotete/engine/ui/text_area_session.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::engine::ui {
using namespace widget_detail;

namespace {
using core::utf8_codepoint;
using core::utf8_codepoints_before;
using core::utf8_decode;
using core::utf8_next;
using core::utf8_previous;

using text_detail::caret_spot;
using text_detail::caret_spot_of;
using text_detail::offset_at_pointer;
using text_detail::text_layout;
using text_detail::text_offset_at;
using text_detail::text_row_at;
using text_detail::text_row_position;
using text_detail::word_at;

/** How many edits the area can undo before the oldest snapshot is dropped. */
constexpr std::size_t undo_limit = 50;

/** Seconds within which a second press counts as a double click. */
constexpr float double_click_window = 0.35F;

/** How fast the painted offset chases the wheel target, and how close it has to
    get before it snaps instead of easing a remaining sliver forever. */
constexpr float scroll_rate = 22.0F;

constexpr float scroll_snap = 0.05F;

/** The source bytes one visual row covers. */
struct row_byte_span {
    std::size_t begin = 0;
    std::size_t end = 0;
};

/** Resolves every row's source span in one walk over the run, because turning a
    row's recorded code point index into a byte offset by rescanning the run
    from its first byte makes painting a selection cost rows times the run
    length. A row never starts before the previous one ends, so the walk never
    has to go back. */
std::vector<row_byte_span> row_byte_spans(const text_layout &layout,
                                          std::string_view text) {
    const std::size_t rows =
        std::min(layout.lines.size(), layout.line_starts.size());

    std::vector<row_byte_span> spans(layout.lines.size());

    if (rows == 0) {
        return spans;
    }

    std::size_t cursor = 0;
    std::size_t index = 0;

    const auto walk_to = [&text, &cursor, &index](std::size_t target) {
        while (index < target && cursor < text.size()) {
            cursor = utf8_next(text, cursor);
            ++index;
        }

        return cursor;
    };

    for (std::size_t row = 0; row < spans.size(); ++row) {
        const std::size_t source = std::min(row, rows - 1);
        const std::string &line = layout.lines.at(source);
        const std::size_t start = layout.line_starts.at(source);

        spans.at(row).begin = walk_to(start);

        spans.at(row).end =
            walk_to(start + utf8_codepoints_before(line, line.size()));
    }

    return spans;
}
} // namespace

/** The layout of this frame's text at the area's width, read through the text
    engine's cache so the painter and the hit test see identical rows. */
std::shared_ptr<const text_detail::text_layout>
text_area_layout(const text_area_session &session) {
    return session.frame->text->layout((*session.text), session.style,
                                       session.content.w);
}

/** Snapshots at most one undo step per frame however many edits the frame
    lands, and drops the history of a buffer the screen swapped underneath it,
    because replaying this field's edits into another field's text would corrupt
    both. */
void text_area_record(text_area_session &session) {
    if (session.recorded) {
        return;
    }

    session.recorded = true;

    widget_state &state = (*session.state);

    if (state.history_text_valid && state.history_text != (*session.text)) {
        state.undo.clear();
        state.redo.clear();
    }

    if (state.undo.size() >= undo_limit) {
        state.undo.erase(state.undo.begin());
    }

    state.undo.push_back({
        .text = (*session.text),
        .caret = state.caret,
        .anchor = state.anchor,
    });

    state.redo.clear();
}

/** Applies an insertion on a copy, so a refused edit records no undo step and
    leaves the buffer and the selection bit for bit untouched. */
bool text_area_insert(text_area_session &session, std::string_view incoming) {
    std::string edited = (*session.text);
    std::size_t caret = session.state->caret;
    std::size_t anchor = session.state->anchor;

    if (!text_insert(edited, caret, anchor, incoming, session.max_length,
                     text_charset::Any)) {
        return false;
    }

    text_area_record(session);

    (*session.text) = std::move(edited);
    session.state->caret = caret;
    session.state->anchor = anchor;

    return true;
}

/** Cutting, Backspace and Delete all replace the selection the same way, so the
    undo snapshot, the caret fold and the change report live once. */
bool text_area_erase_selection(text_area_session &session) {
    if (session.state->caret == session.state->anchor) {
        return false;
    }

    text_area_record(session);

    erase_selected_text((*session.text), session.state->caret,
                        session.state->anchor);

    session.result.changed = true;
    session.moved = true;

    return true;
}

/** Undo and redo are mirrors of each other: one stack feeds the other and the
    restored snapshot carries the selection that belonged to it. `forward` picks
    the pair's direction so the two stacks can never be passed swapped. */
void text_area_replay(text_area_session &session, bool forward) {
    widget_state &state = (*session.state);
    std::vector<text_edit_snapshot> &from = forward ? state.undo : state.redo;

    std::vector<text_edit_snapshot> &to = forward ? state.redo : state.undo;

    to.push_back({
        .text = (*session.text),
        .caret = state.caret,
        .anchor = state.anchor,
    });

    if (to.size() > undo_limit) {
        to.erase(to.begin());
    }

    text_edit_snapshot snapshot = std::move(from.back());

    from.pop_back();

    (*session.text) = std::move(snapshot.text);
    state.caret = snapshot.caret;
    state.anchor = snapshot.anchor;
    session.result.changed = true;
    session.moved = true;
}

/** Validates the history against the buffer only on the frame undo or redo is
    used, so an idle frame never scans and copies a large text just to notice
    the screen swapped it. */
bool text_area_history_synced(text_area_session &session) {
    widget_state &state = (*session.state);

    if (state.history_text_valid && state.history_text == (*session.text)) {
        return true;
    }

    state.undo.clear();
    state.redo.clear();
    state.history_text = (*session.text);
    state.history_text_valid = true;

    return false;
}

/** Moves the caret, folding the anchor unless the press extends the selection;
    every move makes the frame keep the caret in view. */
void text_area_move_to(text_area_session &session, std::size_t offset,
                       bool extend) {
    session.state->caret = offset;

    if (!extend) {
        session.state->anchor = offset;
    }

    session.moved = true;
}

namespace {
/** Resolves the box the text lays out in and the focus this frame gives the
    area; a disabled area must lose the focus it had, or the input method would
    stay parked on a field that ignores every key. */
void prepare_text_area(text_area_session &session) {
    frame_state &frame = (*session.frame);
    widget_state &state = (*session.state);

    session.hot = frame.hot(session.box);

    session.focused = session.enabled && frame.focus_id == session.id &&
                      frame.interactive && !frame.blocked;

    if (!session.enabled) {
        if (frame.focus_id == session.id) {
            frame.focus_id = 0;
        }

        state.anchor = state.caret;
        state.dragging = false;
        state.click_timer = 0.0F;
    }

    drop_idle_selection(state, session.focused);

    session.content = text_content_box(session.box);
    session.line = frame.text->line_height(session.style);
    session.row_step = session.line + session.style.line_gap;
}

/** Resolves the press, the drag and the release: a second press inside the
    window selects the word under the pointer instead of placing the caret, and
    the drag is latched only once the pointer leaves where it went down, both
    axes counting so a purely vertical drag extends a wrapped selection. */
void handle_text_area_pointer(text_area_session &session) {
    frame_state &frame = (*session.frame);
    widget_state &state = (*session.state);

    if (session.enabled && session.hot && frame.mouse_pressed &&
        frame.pressed_id == 0) {
        const bool double_click = state.click_timer > 0.0F;

        state.click_timer = double_click_window;

        begin_pointer_edit(frame, session.id, state);

        session.clicked = true;

        const auto layout = text_area_layout(session);

        if (double_click) {
            const text_row_position position = pointer_position(
                *frame.text, *layout, session.style, session.content,
                state.scroll_shown, session.row_step, frame.mouse);

            const auto [begin, end] =
                word_at(*layout, (*session.text), position);

            state.anchor = begin;
            state.caret = end;
        } else {
            state.caret = offset_at_pointer(*frame.text, *layout,
                                            (*session.text), session.style,
                                            session.content, state.scroll_shown,
                                            session.row_step, frame.mouse);

            state.anchor = state.caret;
        }

        session.moved = true;
    }

    update_drag_latch(frame, session.id, state, session.enabled);

    if (session.enabled && state.dragging && frame.mouse_down &&
        frame.pressed_id == session.id) {
        const auto layout = text_area_layout(session);

        state.caret = offset_at_pointer(
            *frame.text, *layout, (*session.text), session.style,
            session.content, state.scroll_shown, session.row_step, frame.mouse);

        session.moved = true;
    }

    release_pointer_edit(frame, session.id, state);
}

/** A text area keeps its scrollbar drag on a separate widget id: the area's own
    `dragging` means "caret selection drag", so the thumb must not share that
   flag or dragging the bar would rewrite the selection and dragging text would
   tug the bar. The offset it moves still lives on the area. */
widget_id text_area_bar_id(widget_id id) { return (id * 31U) + 7U; }

/** Grabs, drags and pages the vertical scrollbar an overflowing area paints.
   The bar answers whenever the pointer sits in its band and the frame takes
   input, independent of the caret focus that gates the wheel and the one-finger
   pan, so an unfocused area can still be scrolled by its bar. It runs before
   the pointer handler claims the press, which lets a thumb press stop a caret
   from dropping.
 */
void handle_text_area_bar(text_area_session &session,
                          const std::shared_ptr<const text_layout> &layout) {
    frame_state &frame = (*session.frame);
    widget_state &state = (*session.state);

    const widget_id bar_id = text_area_bar_id(session.id);

    widget_state &bar = frame.state(bar_id);

    const float maximum = std::max(0.0F, layout->height - session.content.h);

    if (maximum <= 0.0F) {
        bar.dragging = false;
        return;
    }

    const scroll_metrics metrics =
        scroll_metrics_for(session.content, layout->height);

    if (bar.dragging && !pointer_held(frame)) {
        bar.dragging = false;
    }

    const bool bar_hot = frame.interactive && !frame.blocked &&
                         session.enabled &&
                         scrollbar_hit_rect(metrics, frame.touch.finger_down)
                             .contains(frame.mouse);

    if (bar_hot && frame.mouse_pressed && frame.pressed_id == 0) {
        // The thumb owns the press under its own id, not the area's: every
        // caret path in the pointer handler keys off the area id and the drag
        // latch, so a distinct id lets a thumb press or a page click claim the
        // pointer without also dragging the selection or dropping the caret
        // onto the bar.
        frame.pressed_id = bar_id;

        // Count the thumb press as a click inside this area, so the frame-end
        // focus sweep leaves a focused field focused: scrolling by its bar must
        // not close the keyboard the player is typing with.
        frame.focus_clicked = true;

        const float bar_y = scroll_metrics_bar_y(metrics, state.scroll_shown);

        if (frame.mouse.y >= bar_y &&
            frame.mouse.y < bar_y + metrics.bar_height) {
            bar.dragging = true;
            bar.scroll_grab = frame.mouse.y - bar_y;
        } else {
            const bool above = frame.mouse.y < bar_y;
            state.scroll += above ? -metrics.view.h : metrics.view.h;
        }
    }

    if (bar.dragging) {
        frame.touch_capture = session.id;

        if (metrics.range > 0.0F) {
            state.scroll = scroll_metrics_drag_target(
                metrics, frame.mouse.y - bar.scroll_grab);

            state.scroll_shown = state.scroll;
        }
    }
}

/** Owns the wheel, the one-finger pan and the eased offset of a focused area
    that overflows, keeps the caret in view only on frames it moved so wheeling
    away does not snap the content back, and claims the box for the enclosing
    scroll region through the popup pass the region reads on the next frame. */
void handle_text_area_scroll(text_area_session &session,
                             const std::shared_ptr<const text_layout> &layout) {
    frame_state &frame = (*session.frame);
    widget_state &state = (*session.state);

    const float maximum = std::max(0.0F, layout->height - session.content.h);

    // While the scrollbar thumb is held, the bar itself drives the offset, so
    // the focus-gated wheel and pan must stand down: a finger dragging the
    // thumb also registers a one-finger pan, and letting both run would scroll
    // twice.
    const bool bar_dragging =
        frame.state(text_area_bar_id(session.id)).dragging;

    if (session.focused && session.hot && !bar_dragging &&
        frame.wheel != 0.0F && !frame.wheel_used && maximum > 0.0F) {
        state.scroll -= frame.wheel * wheel_step;
        frame.wheel_used = true;
    }

    if (session.focused && session.hot && !bar_dragging &&
        frame.touch.panning && !finger_taken(frame, session.id) &&
        maximum > 0.0F) {
        state.scroll -= frame.touch.pan_delta.y;
    }

    if (session.focused && maximum > 0.0F) {
        const rect box = session.box;

        // Publish now for any region drawn after this area in the same frame,
        // and queue the popup so an enclosing region, which drew before it,
        // still sees the claim on the next frame; a later area overwrites an
        // earlier one.
        frame.text_scroll_area = box;

        frame.popups.emplace_back(
            [&frame, box] { frame.text_scroll_area = box; });
    }

    if (session.focused && session.moved) {
        const std::size_t row =
            text_row_at(*layout, (*session.text), state.caret).row;

        const float top = static_cast<float>(row) * session.row_step;

        if (top < state.scroll) {
            state.scroll = top;
        } else if (top + session.row_step > state.scroll + session.content.h) {
            state.scroll = top + session.row_step - session.content.h;
        }
    }

    state.scroll = std::clamp(state.scroll, 0.0F, maximum);
    state.scroll_shown = std::clamp(state.scroll_shown, 0.0F, maximum);

    if (std::fabs(state.scroll_shown - state.scroll) < scroll_snap) {
        state.scroll_shown = state.scroll;
    } else {
        state.scroll_shown = engine::core::ease(
            state.scroll_shown, state.scroll, frame.dt, scroll_rate);
    }
}

/** The style the painted rows and the composition share, faded with the panel
    around the area. */
text_style text_area_visible_style(const text_area_session &session) {
    text_style visible = session.style;
    visible.tint = theme::body_text.scaled_alpha(session.alpha);
    return visible;
}

/** Paints the selection band row by row and then the text itself. The newline
    or the spaces a wrap dropped read as selected up to the edge of the content,
    like an ordinary editor paints the end of a wrapped line. */
void draw_text_area_rows(text_area_session &session,
                         const std::shared_ptr<const text_layout> &layout,
                         const caret_paint &paint) {
    frame_state &frame = (*session.frame);
    const widget_state &state = (*session.state);
    const rect &content = session.content;

    if (paint.selecting) {
        const text_selection span = selection_span(state.caret, state.anchor);

        const std::size_t begin = span.begin;
        const std::size_t end = span.end;

        const std::vector<row_byte_span> spans =
            row_byte_spans(*layout, (*session.text));

        float row_top = content.y - state.scroll_shown;

        for (std::size_t row = 0; row < layout->lines.size(); ++row) {
            const std::string &row_text = layout->lines.at(row);

            const std::size_t row_begin = spans.at(row).begin;
            const std::size_t row_end = spans.at(row).end;

            float from = 0.0F;

            if (begin > row_begin) {
                from = begin <= row_end
                           ? frame.text->caret_offset(
                                 row_text, session.style,
                                 std::min(begin - row_begin, row_text.size()))
                           : content.w;
            }

            float to = 0.0F;

            if (end > row_end) {
                to = content.w;
            } else if (end > row_begin) {
                to = frame.text->caret_offset(
                    row_text, session.style,
                    std::min(end - row_begin, row_text.size()));
            }

            if (to > from) {
                frame.draw->fill(
                    {
                        .x = content.x + from,
                        .y = row_top,
                        .w = to - from,
                        .h = session.row_step,
                    },
                    theme::selection.scaled_alpha(session.alpha));
            }

            row_top += session.row_step;
        }
    }

    frame.text->draw(*frame.draw, (*session.text),
                     {
                         .x = content.x,
                         .y = content.y - state.scroll_shown,
                         .w = content.w,
                         .h = layout->height,
                     },
                     text_area_visible_style(session));
}

/** Paints the input method's provisional text and the caret, and publishes the
    caret so the interface lifts it clear of the on-screen keyboard. */
void draw_text_area_overlay(text_area_session &session,
                            const std::shared_ptr<const text_layout> &layout,
                            const caret_paint &paint) {
    frame_state &frame = (*session.frame);
    const widget_state &state = (*session.state);
    const rect &content = session.content;

    const caret_spot spot =
        caret_spot_of(*frame.text, *layout, (*session.text), session.style,
                      {
                          .first_top = content.y - state.scroll_shown,
                          .row_step = session.row_step,
                      },
                      state.caret);

    if (!frame.composition.empty()) {
        frame.text->draw(*frame.draw, frame.composition,
                         {
                             .x = content.x + spot.x,
                             .y = spot.top,
                             .w = content.w - spot.x,
                             .h = session.line,
                         },
                         text_area_visible_style(session));
    }

    const rect caret_box{
        .x = content.x + spot.x,
        .y = spot.top,
        .w = 1.0F,
        .h = session.row_step,
    };

    if (session.focused) {
        publish_text_focus(frame, session.id, session.box, caret_box);
    }

    draw_caret(frame, caret_box, paint.blink, session.alpha);
}
} // namespace

text_input_result text_area(frame_state &frame, widget_id id, const rect &box,
                            std::string &text, std::size_t max_length,
                            bool enabled, float opacity) {
    text_area_session session{
        .frame = &frame,
        .id = id,
        .text = &text,
        .state = &frame.state(id),
        .max_length = max_length,
        .enabled = enabled,
    };

    session.box = box;

    session.style =
        make_text_style(theme::body_size, theme::body_text, text_align::Left);

    session.style.wrap = true;
    session.alpha = std::clamp(opacity, 0.0F, 1.0F);

    session.state->click_timer =
        std::max(0.0F, session.state->click_timer - frame.dt);

    clamp_text_offsets(text, (*session.state));

    prepare_text_area(session);

    session.typed = !frame.text_input.empty();

    const auto layout = text_area_layout(session);

    handle_text_area_bar(session, layout);
    handle_text_area_pointer(session);
    handle_text_area_keys(session);

    handle_text_area_scroll(session, layout);

    const caret_paint paint =
        caret_paint_of(frame, (*session.state), session.focused,
                       session.clicked, session.typed);

    text_field_frame(frame, box, (*session.state), session.focused,
                     session.enabled, session.alpha);

    frame.draw->push_clip(session.content);

    draw_text_area_rows(session, layout, paint);
    draw_text_area_overlay(session, layout, paint);

    frame.draw->pop_clip();

    const scroll_metrics bar =
        scroll_metrics_for(session.content, layout->height);

    if (bar.maximum > 0.0F) {
        const bool bar_hot = frame.interactive && !frame.blocked &&
                             session.enabled &&
                             scrollbar_hit_rect(bar, frame.touch.finger_down)
                                 .contains(frame.mouse);

        widget_state &bar_state = frame.state(text_area_bar_id(id));

        approach_bar(frame, bar_state, bar_hot, bar_state.dragging);

        paint_scrollbar(*frame.draw, bar,
                        {
                            .offset = (*session.state).scroll_shown,
                            .alpha = session.alpha,
                            .hover = bar_state.bar_hover,
                            .drag = bar_state.bar_drag,
                        });
    }

    if (session.result.changed) {
        session.state->history_text = text;
        session.state->history_text_valid = true;
    }

    return session.result;
}
} // namespace manotete::engine::ui
