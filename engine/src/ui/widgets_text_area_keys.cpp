#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/text_area_mapping.h"
#include "manotete/engine/ui/text_area_session.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
using namespace widget_detail;

namespace {
using core::utf8_next;
using core::utf8_previous;

using text_detail::text_offset_at;
using text_detail::text_row_at;
using text_detail::text_row_position;

/// The offset of the word boundary left of the caret.
std::size_t left_control_offset(const text_area_session &session) {
    const std::size_t caret = session.state->caret;
    const std::string &text = (*session.text);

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

/// The offset one character left, crossing into the row above.
std::size_t left_caret_offset(const text_area_session &session) {
    const auto layout = text_area_layout(session);
    const std::string &text = (*session.text);

    const text_row_position position =
        text_row_at(*layout, text, session.state->caret);

    if (position.column > 0) {
        return text_offset_at(
            *layout, text,
            {
                .row = position.row,
                .column = utf8_previous(layout->lines.at(position.row),
                                        position.column),
            });
    }

    if (position.row > 0) {
        return text_offset_at(
            *layout, text,
            {
                .row = position.row - 1,
                .column = layout->lines.at(position.row - 1).size(),
            });
    }

    return 0;
}

/// The offset of the word boundary right of the caret.
std::size_t right_control_offset(const text_area_session &session) {
    const std::size_t caret = session.state->caret;
    const std::string &text = (*session.text);

    std::size_t newline = text.find('\n', caret);

    if (newline == caret) {
        newline = text.find('\n', caret + 1);
    }

    return newline == std::string_view::npos ? text.size() : newline;
}

/// The offset one character right, crossing into the row below.
std::size_t right_caret_offset(const text_area_session &session) {
    const auto layout = text_area_layout(session);
    const std::string &text = (*session.text);

    const text_row_position position =
        text_row_at(*layout, text, session.state->caret);

    const std::string &row_text = layout->lines.at(position.row);

    if (position.column < row_text.size()) {
        return text_offset_at(
            *layout, text,
            {
                .row = position.row,
                .column = utf8_next(row_text, position.column),
            });
    }

    if (position.row + 1 < layout->lines.size()) {
        return text_offset_at(*layout, text,
                              {.row = position.row + 1, .column = 0});
    }

    return text.size();
}

/// The offset of the row start under the caret.
std::size_t home_row_offset(const text_area_session &session) {
    const auto layout = text_area_layout(session);

    const std::size_t row =
        text_row_at(*layout, (*session.text), session.state->caret).row;

    return text_offset_at(*layout, (*session.text), {.row = row, .column = 0});
}

/// The offset of the row end under the caret.
std::size_t end_row_offset(const text_area_session &session) {
    const auto layout = text_area_layout(session);

    const std::size_t row =
        text_row_at(*layout, (*session.text), session.state->caret).row;

    return text_offset_at(*layout, (*session.text),
                          {.row = row, .column = layout->lines.at(row).size()});
}

/// Moves the caret one row up or down, keeping the horizontal position so it
/// stays near its old place across wrapped rows of a different length.
void move_caret_vertically(text_area_session &session, bool up, bool extend) {
    frame_state &frame = (*session.frame);
    const auto layout = text_area_layout(session);
    const std::string &text = (*session.text);

    const text_row_position position =
        text_row_at(*layout, text, session.state->caret);

    std::size_t target = position.row;

    if (up && position.row > 0) {
        target = position.row - 1;
    } else if (!up && position.row + 1 < layout->lines.size()) {
        target = position.row + 1;
    }

    if (target == position.row) {
        return;
    }

    const float column = frame.text->caret_offset(
        layout->lines.at(position.row), session.style, position.column);

    const std::size_t target_column = frame.text->caret_index(
        layout->lines.at(target), session.style, column);

    text_area_move_to(
        session,
        text_offset_at(*layout, text, {.row = target, .column = target_column}),
        extend);
}

/// Deletes the selected range, or the character before the caret.
void key_backspace(text_area_session &session) {
    if (text_area_erase_selection(session)) {
        return;
    }

    widget_state &state = (*session.state);

    if (state.caret == 0) {
        return;
    }

    text_area_record(session);

    if (erase_previous_codepoint((*session.text), state)) {
        session.result.changed = true;
        session.moved = true;
    }
}

/// Deletes the selected range, or the character after the caret.
void key_delete(text_area_session &session) {
    if (text_area_erase_selection(session)) {
        return;
    }

    widget_state &state = (*session.state);

    if (state.caret >= session.text->size()) {
        return;
    }

    text_area_record(session);

    if (erase_next_codepoint((*session.text), state.caret)) {
        session.result.changed = true;
        session.moved = true;
    }
}

/// Inserts one string and reports the edit to the screen.
void insert_typed_text(text_area_session &session, std::string_view incoming) {
    if (!text_area_insert(session, incoming)) {
        return;
    }

    session.result.changed = true;
    session.moved = true;
}

void key_select_all(text_area_session &session) {
    select_all((*session.text), (*session.state));
    session.moved = true;
}

void key_copy_or_cut(text_area_session &session, bool cut) {
    if (!copy_selection((*session.text), session.state->caret,
                        session.state->anchor)) {
        return;
    }

    if (cut) {
        text_area_erase_selection(session);
    }
}

void key_paste(text_area_session &session) {
    const std::optional<std::string> pasted_source = clipboard_text();

    if (!pasted_source) {
        return;
    }

    insert_typed_text(session, strip_carriage_returns(*pasted_source));
}

void key_undo(text_area_session &session) {
    widget_state &state = (*session.state);

    if (!text_area_history_synced(session) || state.undo.empty()) {
        return;
    }

    text_area_replay(session, true);
}

void key_redo(text_area_session &session) {
    widget_state &state = (*session.state);

    if (!text_area_history_synced(session) || state.redo.empty()) {
        return;
    }

    text_area_replay(session, false);
}

/// Moves the caret for the arrow/Home/End keys, honouring the word-level jump
/// that Ctrl adds and keeping or extending the selection per Shift.
void move_for_key(text_area_session &session, const key_event &key) {
    const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;
    const bool control = (key.modifiers & SDL_KMOD_CTRL) != 0;

    switch (key.keycode) {
    case SDLK_LEFT:
        text_area_move_to(session,
                          control ? left_control_offset(session)
                                  : left_caret_offset(session),
                          extend);

        break;
    case SDLK_RIGHT:
        text_area_move_to(session,
                          control ? right_control_offset(session)
                                  : right_caret_offset(session),
                          extend);

        break;
    case SDLK_HOME:
        text_area_move_to(session, control ? 0 : home_row_offset(session),
                          extend);

        break;
    case SDLK_END:
        text_area_move_to(
            session, control ? session.text->size() : end_row_offset(session),
            extend);

        break;
    default:
        break;
    }
}

/// Runs the Ctrl clipboard and history commands, ignoring them entirely when
/// Ctrl is not held so the same keys still type normally.
void apply_command(text_area_session &session, const key_event &key) {
    if ((key.modifiers & SDL_KMOD_CTRL) == 0) {
        return;
    }

    switch (key.keycode) {
    case SDLK_A:
        key_select_all(session);
        break;
    case SDLK_C:
        key_copy_or_cut(session, false);
        break;
    case SDLK_X:
        key_copy_or_cut(session, true);
        break;
    case SDLK_V:
        key_paste(session);
        break;
    case SDLK_Z:
        key_undo(session);
        break;
    case SDLK_Y:
        key_redo(session);
        break;
    default:
        break;
    }
}
} // namespace

/// Consumes the keys and the input method text the focused area owns; the input
/// method keeps the keys while it composes, and an edit replaces the selection
/// before the length limit is checked. Ctrl+Left and Ctrl+Right jump between
/// logical lines, looking past a newline the caret already sits on, Ctrl+Home
/// and Ctrl+End reach the document ends, and Up and Down keep the caret's x
/// position so it stays near its old place across wrapped rows of a different
/// length.
void handle_text_area_keys(text_area_session &session) {
    if (!session.focused) {
        return;
    }

    frame_state &frame = (*session.frame);

    session.result.focused = true;

    if (frame.composition.empty()) {
        for (const key_event &key : frame.keys) {
            const bool extend = (key.modifiers & SDL_KMOD_SHIFT) != 0;

            switch (key.keycode) {
            case SDLK_BACKSPACE:
                key_backspace(session);
                break;
            case SDLK_DELETE:
                key_delete(session);
                break;
            case SDLK_LEFT:
            case SDLK_RIGHT:
            case SDLK_HOME:
            case SDLK_END:
                move_for_key(session, key);
                break;
            case SDLK_UP:
            case SDLK_DOWN:
                move_caret_vertically(session, key.keycode == SDLK_UP, extend);
                break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                insert_typed_text(session, "\n");
                break;
            default:
                apply_command(session, key);
                break;
            }
        }
    }

    // A finished string is applied even while a composition stays open: the
    // platform reports only committed text here, so refusing it for the
    // duration of the composition would lose a candidate confirmed in the same
    // frame the next one began. `text_input` keeps the same rule for
    // single-line fields.
    if (!frame.text_input.empty()) {
        const std::string incoming = strip_carriage_returns(frame.text_input);
        frame.text_input.clear();
        insert_typed_text(session, incoming);
    }
}
} // namespace manotete::engine::ui
