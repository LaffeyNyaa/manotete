#include "manotete/engine/ui/text_area_editor.h"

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
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_area_key_handler.h"
#include "manotete/engine/ui/text_area_mapping.h"
#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::engine::ui {
using namespace widget_detail;
using text_detail::caret_spot;
using text_detail::row_byte_span;
using text_detail::row_byte_spans;
using text_detail::text_area_mapping;
using text_detail::text_layout;
using text_detail::text_offset_at;
using text_detail::text_row_at;
using text_detail::text_row_position;
using text_detail::word_at;

struct text_area_editor::impl {
    static constexpr std::size_t undo_limit = 50;
    static constexpr float double_click_window = 0.35F;

    text_area_editor *owner;
    class frame *frame;
    surface_painter *painter;
    text_field_widget *fields;
    text_edit_buffer *buffer;
    text_area_session *session = nullptr;

    impl(text_area_editor &editor, class frame &target,
         surface_painter *surface, text_field_widget *text_fields,
         text_edit_buffer &editing)
        : owner(&editor), frame(&target), painter(surface), fields(text_fields),
          buffer(&editing) {}

    [[nodiscard]] std::shared_ptr<const text_layout> layout() const {
        return painter->text().layout(*session->text, session->style,
                                      session->content.w);
    }

    void record() const {
        if (session->recorded) {
            return;
        }

        session->recorded = true;

        widget_state &state = *session->state;

        if (state.history_text_valid && state.history_text != *session->text) {
            state.undo.clear();
            state.redo.clear();
        }

        if (state.undo.size() >= undo_limit) {
            state.undo.erase(state.undo.begin());
        }

        state.undo.push_back({
            .text = *session->text,
            .caret = state.caret,
            .anchor = state.anchor,
        });

        state.redo.clear();
    }

    [[nodiscard]] bool insert(std::string_view incoming) const {
        std::string edited = *session->text;
        std::size_t caret = session->state->caret;
        std::size_t anchor = session->state->anchor;

        if (!text_edit_buffer::text_insert(edited, caret, anchor, incoming,
                                           session->max_length,
                                           text_charset::Any)) {
            return false;
        }

        record();

        *session->text = std::move(edited);
        session->state->caret = caret;
        session->state->anchor = anchor;

        return true;
    }

    [[nodiscard]] bool erase_selection() const {
        if (session->state->caret == session->state->anchor) {
            return false;
        }

        record();

        text_edit_buffer::erase_selected_text(
            *session->text, session->state->caret, session->state->anchor);

        session->result.changed = true;
        session->moved = true;

        return true;
    }

    void replay(bool forward) const {
        widget_state &state = *session->state;

        std::vector<text_edit_snapshot> &from =
            forward ? state.undo : state.redo;

        std::vector<text_edit_snapshot> &to = forward ? state.redo : state.undo;

        to.push_back({
            .text = *session->text,
            .caret = state.caret,
            .anchor = state.anchor,
        });

        if (to.size() > undo_limit) {
            to.erase(to.begin());
        }

        text_edit_snapshot snapshot = std::move(from.back());
        from.pop_back();

        *session->text = std::move(snapshot.text);
        state.caret = snapshot.caret;
        state.anchor = snapshot.anchor;
        session->result.changed = true;
        session->moved = true;
    }

    [[nodiscard]] bool history_synced() const {
        widget_state &state = *session->state;

        if (state.history_text_valid && state.history_text == *session->text) {
            return true;
        }

        state.undo.clear();
        state.redo.clear();
        state.history_text = *session->text;
        state.history_text_valid = true;

        return false;
    }

    void move_to(std::size_t offset, bool extend) const {
        session->state->caret = offset;

        if (!extend) {
            session->state->anchor = offset;
        }

        session->moved = true;
    }

    void prepare() const {
        widget_state &state = *session->state;

        session->hot = frame->hot(session->box);

        session->focused =
            session->enabled && frame->focus().focus_id() == session->id &&
            frame->focus().interactive() && !frame->focus().blocked();

        if (!session->enabled) {
            if (frame->focus().focus_id() == session->id) {
                frame->focus().set_focus_id(0);
            }

            state.anchor = state.caret;
            state.dragging = false;
            state.click_timer = 0.0F;
        }

        text_edit_buffer::drop_idle_selection(state, session->focused);

        session->content = widget_detail::text_content_box(session->box);
        session->line = painter->text().line_height(session->style);
        session->row_step = session->line + session->style.line_gap;
    }

    void handle_pointer() const {
        widget_state &state = *session->state;
        const auto buttons = frame->pointer().buttons();

        if (session->enabled && session->hot && buttons.pressed &&
            frame->focus().pressed_id() == 0) {
            const bool double_click = state.click_timer > 0.0F;

            state.click_timer = double_click_window;

            fields->begin_pointer_edit(session->id, state);

            session->clicked = true;

            const auto current_layout = layout();

            if (double_click) {
                const text_row_position position =
                    text_area_mapping::pointer_position(
                        painter->text(), *current_layout, session->style,
                        session->content, state.scroll_shown, session->row_step,
                        frame->pointer().mouse());

                const auto [begin, end] =
                    word_at(*current_layout, *session->text, position);

                state.anchor = begin;
                state.caret = end;
            } else {
                state.caret = text_area_mapping::offset_at_pointer(
                    painter->text(), *current_layout, *session->text,
                    session->style, session->content, state.scroll_shown,
                    session->row_step, frame->pointer().mouse());

                state.anchor = state.caret;
            }

            session->moved = true;
        }

        fields->update_drag_latch(session->id, state, session->enabled);

        if (session->enabled && state.dragging && buttons.down &&
            frame->focus().pressed_id() == session->id) {
            const auto current_layout = layout();

            state.caret = text_area_mapping::offset_at_pointer(
                painter->text(), *current_layout, *session->text,
                session->style, session->content, state.scroll_shown,
                session->row_step, frame->pointer().mouse());

            session->moved = true;
        }

        fields->release_pointer_edit(session->id, state);
    }

    /// A text area keeps its scrollbar drag on a separate widget id: the area's
    /// own `dragging` means "caret selection drag", so the thumb must not share
    /// that flag or dragging the bar would rewrite the selection.
    static widget_id bar_id(widget_id id) { return (id * 31U) + 7U; }

    void
    handle_bar(const std::shared_ptr<const text_layout> &current_layout) const {
        widget_state &state = *session->state;
        const widget_id thumb_id = bar_id(session->id);
        widget_state &bar = frame->state(thumb_id);
        const auto buttons = frame->pointer().buttons();

        const float maximum =
            std::max(0.0F, current_layout->height - session->content.h);

        if (maximum <= 0.0F) {
            bar.dragging = false;
            return;
        }

        const scroll_metrics metrics =
            scroll_metrics_for(session->content, current_layout->height);

        if (bar.dragging && !fields->pointer_held()) {
            bar.dragging = false;
        }

        const bool bar_hot = frame->scrollbar_hot(metrics, session->enabled);

        if (bar_hot && buttons.pressed && frame->focus().pressed_id() == 0) {
            // The thumb owns the press under its own id, not the area's: every
            // caret path keys off the area id and the drag latch, so a distinct
            // id lets a thumb press claim the pointer without also dragging the
            // selection or dropping the caret onto the bar.
            frame->focus().set_pressed_id(thumb_id);

            // Count the thumb press as a click inside this area, so the frame
            // end focus sweep leaves a focused field focused.
            frame->focus().set_focus_clicked(true);

            const float bar_y =
                scroll_metrics_bar_y(metrics, state.scroll_shown);

            if (frame->pointer().mouse().y >= bar_y &&
                frame->pointer().mouse().y < bar_y + metrics.bar_height) {
                bar.dragging = true;
                bar.scroll_grab = frame->pointer().mouse().y - bar_y;
            } else {
                const bool above = frame->pointer().mouse().y < bar_y;
                state.scroll += above ? -metrics.view.h : metrics.view.h;
            }
        }

        if (bar.dragging) {
            frame->focus().set_touch_capture(session->id);

            if (metrics.range > 0.0F) {
                state.scroll = scroll_metrics_drag_target(
                    metrics, frame->pointer().mouse().y - bar.scroll_grab);

                state.scroll_shown = state.scroll;
            }
        }
    }

    void
    handle_scroll(const std::shared_ptr<const text_layout> &current_layout) {
        widget_state &state = *session->state;

        const float maximum =
            std::max(0.0F, current_layout->height - session->content.h);

        const auto wheel = frame->pointer().wheel();
        const auto &touch = frame->pointer().touch();
        const bool bar_dragging = frame->state(bar_id(session->id)).dragging;

        if (session->focused && session->hot && !bar_dragging &&
            wheel.step != 0.0F && !wheel.used && maximum > 0.0F) {
            state.scroll -= wheel.step * wheel_step;
            frame->pointer().set_wheel_used(true);
        }

        if (session->focused && session->hot && !bar_dragging &&
            touch.panning && !fields->finger_taken(session->id) &&
            maximum > 0.0F) {
            state.scroll -= touch.pan_delta.y;
        }

        if (session->focused && maximum > 0.0F) {
            const rect box = session->box;

            // Publish now for any region drawn after this area in the same
            // frame, and queue the popup so an enclosing region, which drew
            // before it, still sees the claim on the next frame.
            frame->pointer().set_text_scroll_area(box);

            frame->deferred().queue_popup([&frame = this->frame, box] {
                frame->pointer().set_text_scroll_area(box);
            });
        }

        if (session->focused && session->moved) {
            const std::size_t row =
                text_row_at(*current_layout, *session->text, state.caret).row;

            const float top = static_cast<float>(row) * session->row_step;

            if (top < state.scroll) {
                state.scroll = top;
            } else if (top + session->row_step >
                       state.scroll + session->content.h) {
                state.scroll = top + session->row_step - session->content.h;
            }
        }

        state.scroll = std::clamp(state.scroll, 0.0F, maximum);
        state.scroll_shown = std::clamp(state.scroll_shown, 0.0F, maximum);

        if (std::fabs(state.scroll_shown - state.scroll) <
            widget_detail::scroll_snap) {
            state.scroll_shown = state.scroll;
        } else {
            state.scroll_shown = engine::core::ease(
                state.scroll_shown, {
                                        .target = state.scroll,
                                        .delta_time = frame->metrics().dt(),
                                        .rate = widget_detail::scroll_rate,
                                    });
        }
    }

    [[nodiscard]] text_style visible_style() const {
        text_style visible = session->style;
        visible.tint = theme::body_text.scaled_alpha(session->alpha);
        return visible;
    }

    void draw_rows(const std::shared_ptr<const text_layout> &current_layout,
                   const widget_detail::caret_paint &paint) const {
        widget_state &state = *session->state;
        const rect &content = session->content;

        if (paint.selecting) {
            const widget_detail::text_selection span =
                widget_detail::selection_span(state.caret, state.anchor);

            const std::size_t begin = span.begin;
            const std::size_t end = span.end;

            if (state.row_spans_layout != current_layout) {
                state.row_spans =
                    row_byte_spans(*current_layout, *session->text);

                state.row_spans_layout = current_layout;
            }

            const std::vector<row_byte_span> &spans = state.row_spans;

            float row_top = content.y - state.scroll_shown;

            for (std::size_t row = 0; row < current_layout->lines.size();
                 ++row) {
                const std::string &row_text = current_layout->lines.at(row);

                const std::size_t row_begin = spans.at(row).begin;
                const std::size_t row_end = spans.at(row).end;

                float from = 0.0F;

                if (begin > row_begin) {
                    from =
                        begin <= row_end
                            ? painter->text().caret_offset(
                                  row_text, session->style,
                                  std::min(begin - row_begin, row_text.size()))
                            : content.w;
                }

                float to = 0.0F;

                if (end > row_end) {
                    to = content.w;
                } else if (end > row_begin) {
                    to = painter->text().caret_offset(
                        row_text, session->style,
                        std::min(end - row_begin, row_text.size()));
                }

                if (to > from) {
                    painter->draw().fill(
                        {
                            .x = content.x + from,
                            .y = row_top,
                            .w = to - from,
                            .h = session->row_step,
                        },
                        theme::selection.scaled_alpha(session->alpha));
                }

                row_top += session->row_step;
            }
        }

        painter->text().draw(painter->draw(), *session->text,
                             {
                                 .x = content.x,
                                 .y = content.y - state.scroll_shown,
                                 .w = content.w,
                                 .h = current_layout->height,
                             },
                             visible_style());
    }

    void draw_overlay(const std::shared_ptr<const text_layout> &current_layout,
                      const widget_detail::caret_paint &paint) const {
        const widget_state &state = *session->state;
        const rect &content = session->content;

        const caret_spot spot = text_area_mapping::caret_spot_of(
            painter->text(), *current_layout, *session->text, session->style,
            {
                .first_top = content.y - state.scroll_shown,
                .row_step = session->row_step,
            },
            state.caret);

        if (!frame->keys().composition().empty()) {
            painter->text().draw(painter->draw(), frame->keys().composition(),
                                 {
                                     .x = content.x + spot.x,
                                     .y = spot.top,
                                     .w = content.w - spot.x,
                                     .h = session->line,
                                 },
                                 visible_style());
        }

        const rect caret_box{
            .x = content.x + spot.x,
            .y = spot.top,
            .w = 1.0F,
            .h = session->row_step,
        };

        if (session->focused) {
            fields->publish_text_focus(session->id, session->box, caret_box);
        }

        painter->draw_caret(caret_box, paint.blink, session->alpha);
    }

    void handle_keys() const;

    text_input_result run() {
        widget_state &state = *session->state;

        state.click_timer =
            std::max(0.0F, state.click_timer - frame->metrics().dt());

        text_edit_buffer::clamp_text_offsets(*session->text, state);

        prepare();

        session->typed = !frame->keys().text_input().empty();

        const auto current_layout = layout();

        handle_bar(current_layout);
        handle_pointer();
        handle_keys();

        handle_scroll(current_layout);

        const widget_detail::caret_paint paint = fields->caret_paint_of(
            state, session->focused, session->clicked, session->typed);

        fields->text_field_frame(session->box, state, session->focused,
                                 session->enabled, session->alpha);

        painter->draw().push_clip(session->content);

        draw_rows(current_layout, paint);
        draw_overlay(current_layout, paint);

        painter->draw().pop_clip();

        const scroll_metrics bar =
            scroll_metrics_for(session->content, current_layout->height);

        if (bar.maximum > 0.0F) {
            const widget_detail::scrollbar_view shown{
                .offset = state.scroll_shown,
                .alpha = session->alpha,
            };

            const widget_state &bar_state = frame->state(bar_id(session->id));
            const bool hot = frame->scrollbar_hot(bar, session->enabled);

            painter->draw_scrollbar(frame->state(bar_id(session->id)), bar,
                                    shown, hot, bar_state.dragging);
        }

        if (session->result.changed) {
            state.history_text = *session->text;
            state.history_text_valid = true;
        }

        return session->result;
    }
};

void text_area_editor::impl::handle_keys() const {
    text_area_key_handler{*owner, *frame, painter, *session}.handle_keys();
}

text_area_editor::text_area_editor(frame &target, surface_painter *painter,
                                   text_field_widget *fields)
    : impl_(std::make_unique<impl>(*this, target, painter, fields,
                                   target.buffer())) {}

text_area_editor::~text_area_editor() = default;

void text_area_editor::bind(text_area_session &session) {
    impl_->session = &session;
}

text_input_result text_area_editor::run() { return impl_->run(); }

std::shared_ptr<const text_detail::text_layout>
text_area_editor::layout() const {
    return impl_->layout();
}

void text_area_editor::record() { impl_->record(); }

bool text_area_editor::insert(std::string_view incoming) {
    return impl_->insert(incoming);
}

bool text_area_editor::erase_selection() { return impl_->erase_selection(); }

void text_area_editor::replay(bool forward) { impl_->replay(forward); }

bool text_area_editor::history_synced() { return impl_->history_synced(); }

void text_area_editor::move_to(std::size_t offset, bool extend) {
    impl_->move_to(offset, extend);
}

void text_area_editor::handle_keys() const { impl_->handle_keys(); }
} // namespace manotete::engine::ui
