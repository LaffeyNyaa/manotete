#include "manotete/engine/ui/text_area_key_handler.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_area_editor.h"
#include "manotete/engine/ui/text_area_mapping.h"
#include "manotete/engine/ui/text_area_session.h"
#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
using namespace widget_detail;
using text_detail::text_layout;
using text_detail::text_offset_at;
using text_detail::text_row_at;
using text_detail::text_row_position;

struct text_area_key_handler::impl {
    text_area_editor *editor;
    class frame *target;
    surface_painter *painter;
    text_area_session *session;

    impl(text_area_editor &owner, class frame &frame_target,
         surface_painter *surface, text_area_session &active)
        : editor(&owner), target(&frame_target), painter(surface),
          session(&active) {}

    [[nodiscard]] std::size_t left_control_offset() const {
        const std::size_t caret = session->state->caret;
        const std::string &text = *session->text;

        if (caret == 0) {
            return 0;
        }

        std::size_t newline = text.rfind('\n', caret - 1);

        if (newline != std::string_view::npos && newline + 1 == caret) {
            newline = newline == 0 ? std::string_view::npos
                                   : text.rfind('\n', newline - 1);
        }

        return newline == std::string_view::npos ? 0 : newline + 1;
    }

    [[nodiscard]] std::size_t left_caret_offset() const {
        const auto current_layout = editor->layout();
        const std::string &text = *session->text;

        const text_row_position position =
            text_row_at(*current_layout, text, session->state->caret);

        if (position.column > 0) {
            return text_offset_at(
                *current_layout, text,
                {
                    .row = position.row,
                    .column = core::utf8_previous(
                        current_layout->lines.at(position.row),
                        position.column),
                });
        }

        if (position.row > 0) {
            return text_offset_at(
                *current_layout, text,
                {
                    .row = position.row - 1,
                    .column = current_layout->lines.at(position.row - 1).size(),
                });
        }

        return 0;
    }

    [[nodiscard]] std::size_t right_control_offset() const {
        const std::size_t caret = session->state->caret;
        const std::string &text = *session->text;

        std::size_t newline = text.find('\n', caret);

        if (newline == caret) {
            newline = text.find('\n', caret + 1);
        }

        return newline == std::string_view::npos ? text.size() : newline;
    }

    [[nodiscard]] std::size_t right_caret_offset() const {
        const auto current_layout = editor->layout();
        const std::string &text = *session->text;

        const text_row_position position =
            text_row_at(*current_layout, text, session->state->caret);

        const std::string &row_text = current_layout->lines.at(position.row);

        if (position.column < row_text.size()) {
            return text_offset_at(
                *current_layout, text,
                {
                    .row = position.row,
                    .column = core::utf8_next(row_text, position.column),
                });
        }

        if (position.row + 1 < current_layout->lines.size()) {
            return text_offset_at(*current_layout, text,
                                  {.row = position.row + 1, .column = 0});
        }

        return text.size();
    }

    [[nodiscard]] std::size_t home_row_offset() const {
        const auto current_layout = editor->layout();

        const std::size_t row =
            text_row_at(*current_layout, *session->text, session->state->caret)
                .row;

        return text_offset_at(*current_layout, *session->text,
                              {.row = row, .column = 0});
    }

    [[nodiscard]] std::size_t end_row_offset() const {
        const auto current_layout = editor->layout();

        const std::size_t row =
            text_row_at(*current_layout, *session->text, session->state->caret)
                .row;

        return text_offset_at(
            *current_layout, *session->text,
            {.row = row, .column = current_layout->lines.at(row).size()});
    }

    void move_caret_vertically(bool up, bool extend) const {
        const auto current_layout = editor->layout();
        const std::string &text = *session->text;

        const text_row_position position =
            text_row_at(*current_layout, text, session->state->caret);

        std::size_t target_row = position.row;

        if (up && position.row > 0) {
            target_row = position.row - 1;
        } else if (!up && position.row + 1 < current_layout->lines.size()) {
            target_row = position.row + 1;
        }

        if (target_row == position.row) {
            return;
        }

        const float column =
            painter->text().caret_offset(current_layout->lines.at(position.row),
                                         session->style, position.column);

        const std::size_t target_column = painter->text().caret_index(
            current_layout->lines.at(target_row), session->style, column);

        editor->move_to(
            text_offset_at(*current_layout, text,
                           {.row = target_row, .column = target_column}),
            extend);
    }

    void key_backspace() const {
        if (editor->erase_selection()) {
            return;
        }

        widget_state &state = *session->state;

        if (state.caret == 0) {
            return;
        }

        editor->record();

        if (text_edit_buffer::erase_backward(*session->text, state)) {
            session->result.changed = true;
            session->moved = true;
        }
    }

    void key_delete() const {
        if (editor->erase_selection()) {
            return;
        }

        widget_state &state = *session->state;

        if (state.caret >= session->text->size()) {
            return;
        }

        editor->record();

        if (text_edit_buffer::erase_forward(*session->text, state)) {
            session->result.changed = true;
            session->moved = true;
        }
    }

    void insert_typed_text(std::string_view incoming) const {
        if (!editor->insert(incoming)) {
            return;
        }

        session->result.changed = true;
        session->moved = true;
    }

    void key_select_all() const {
        text_edit_buffer::select_all(*session->text, *session->state);
        session->moved = true;
    }

    void key_copy_or_cut(bool cut) const {
        if (!text_edit_buffer::copy_selection(*session->text,
                                              session->state->caret,
                                              session->state->anchor)) {
            return;
        }

        if (cut) {
            static_cast<void>(editor->erase_selection());
        }
    }

    void key_paste() const {
        const std::optional<std::string> pasted_source =
            text_edit_buffer::clipboard_text();

        if (!pasted_source) {
            return;
        }

        insert_typed_text(
            widget_detail::strip_carriage_returns(*pasted_source));
    }

    void key_undo() const {
        widget_state &state = *session->state;

        if (!editor->history_synced() || state.undo.empty()) {
            return;
        }

        editor->replay(true);
    }

    void key_redo() const {
        widget_state &state = *session->state;

        if (!editor->history_synced() || state.redo.empty()) {
            return;
        }

        editor->replay(false);
    }

    void move_for_key(const key_event &key) const {
        const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;
        const bool control = (key.modifiers & SDL_KMOD_CTRL) != 0;

        switch (key.keycode) {
        case SDLK_LEFT:
            editor->move_to(
                control ? left_control_offset() : left_caret_offset(), extend);

            break;
        case SDLK_RIGHT:
            editor->move_to(control ? right_control_offset()
                                    : right_caret_offset(),
                            extend);

            break;
        case SDLK_HOME:
            editor->move_to(control ? 0 : home_row_offset(), extend);
            break;
        case SDLK_END:
            editor->move_to(control ? session->text->size() : end_row_offset(),
                            extend);

            break;
        default:
            break;
        }
    }

    void apply_command(const key_event &key) const {
        switch (widget_detail::edit_command_of(key)) {
        case widget_detail::edit_command::SelectAll:
            key_select_all();
            break;
        case widget_detail::edit_command::Copy:
            key_copy_or_cut(false);
            break;
        case widget_detail::edit_command::Cut:
            key_copy_or_cut(true);
            break;
        case widget_detail::edit_command::Paste:
            key_paste();
            break;
        case widget_detail::edit_command::Undo:
            key_undo();
            break;
        case widget_detail::edit_command::Redo:
            key_redo();
            break;
        default:
            break;
        }
    }

    void handle_keys() const {
        if (!session->focused) {
            return;
        }

        session->result.focused = true;

        if (target->keys().composition().empty()) {
            for (const key_event &key : target->keys().keys()) {
                const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;

                switch (key.keycode) {
                case SDLK_BACKSPACE:
                    key_backspace();
                    break;
                case SDLK_DELETE:
                    key_delete();
                    break;
                case SDLK_LEFT:
                case SDLK_RIGHT:
                case SDLK_HOME:
                case SDLK_END:
                    move_for_key(key);
                    break;
                case SDLK_UP:
                case SDLK_DOWN:
                    move_caret_vertically(key.keycode == SDLK_UP, extend);
                    break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    insert_typed_text("\n");
                    break;
                default:
                    apply_command(key);
                    break;
                }
            }
        }

        // A finished string is applied even while a composition stays open:
        // the platform reports only committed text here, so refusing it for the
        // duration of the composition would lose a candidate confirmed in the
        // same frame the next one began.
        if (!target->keys().text_input().empty()) {
            const std::string incoming = widget_detail::strip_carriage_returns(
                target->keys().text_input());

            target->keys().clear_text_input();
            insert_typed_text(incoming);
        }
    }
};

text_area_key_handler::text_area_key_handler(text_area_editor &editor,
                                             frame &target,
                                             surface_painter *painter,
                                             text_area_session &session)
    : impl_(std::make_unique<impl>(editor, target, painter, session)) {}

text_area_key_handler::~text_area_key_handler() = default;

void text_area_key_handler::handle_keys() const { impl_->handle_keys(); }
} // namespace manotete::engine::ui
