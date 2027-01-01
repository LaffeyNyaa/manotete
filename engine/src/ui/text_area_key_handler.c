#include "manotete/engine/ui/text_area_key_handler.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_area_editor.h"
#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_layout.h"
#include "manotete/engine/ui/widget_common.h"

typedef struct {
    mano_text_area_editor_t *editor;
    mano_frame_t *frame;
    mano_surface_painter_t *painter;
    mano_text_area_session_t *session;
} mano_key_context_t;

static size_t rfind_newline_before(const char *text, size_t before) {
    for (size_t at = before; at > 0U;) {
        --at;

        if (text[at] == '\n') {
            return at;
        }
    }

    return SIZE_MAX;
}

static size_t find_newline_after(const char *text, size_t size, size_t from) {
    for (size_t at = from; at < size; ++at) {
        if (text[at] == '\n') {
            return at;
        }
    }

    return SIZE_MAX;
}

static size_t left_control_offset(const mano_key_context_t *ctx) {
    const char *text = ctx->session->text->data;
    const size_t caret = ctx->session->state->caret;

    if (caret == 0U || text == NULL) {
        return 0U;
    }

    size_t newline = rfind_newline_before(text, caret);

    if (newline != SIZE_MAX && newline + 1U == caret) {
        newline =
            newline == 0U ? SIZE_MAX : rfind_newline_before(text, newline);
    }

    return newline == SIZE_MAX ? 0U : newline + 1U;
}

static size_t left_caret_offset(const mano_key_context_t *ctx) {
    const mano_text_layout_t *layout =
        mano_text_area_editor_layout(ctx->editor);

    const char *text = ctx->session->text->data;
    const size_t size = ctx->session->text->size;

    if (layout == NULL || layout->count == 0U) {
        return 0U;
    }

    const mano_text_row_position_t position =
        mano_text_row_at(layout, text, size, ctx->session->state->caret);

    if (position.column > 0U) {
        const mano_text_row_t *line = &layout->items[position.row];

        const size_t previous =
            mano_utf8_previous(line->text, line->size, position.column);

        return mano_text_offset_at(layout, text, size,
                                   (mano_text_row_position_t){
                                       .row = position.row,
                                       .column = previous,
                                   });
    }

    if (position.row > 0U) {
        const mano_text_row_t *line = &layout->items[position.row - 1U];

        return mano_text_offset_at(layout, text, size,
                                   (mano_text_row_position_t){
                                       .row = position.row - 1U,
                                       .column = line->size,
                                   });
    }

    return 0U;
}

static size_t right_control_offset(const mano_key_context_t *ctx) {
    const char *text = ctx->session->text->data;
    const size_t size = ctx->session->text->size;
    const size_t caret = ctx->session->state->caret;

    if (text == NULL) {
        return 0U;
    }

    size_t newline = find_newline_after(text, size, caret);

    if (newline == caret) {
        newline = find_newline_after(text, size, caret + 1U);
    }

    return newline == SIZE_MAX ? size : newline;
}

static size_t right_caret_offset(const mano_key_context_t *ctx) {
    const mano_text_layout_t *layout =
        mano_text_area_editor_layout(ctx->editor);

    const char *text = ctx->session->text->data;
    const size_t size = ctx->session->text->size;

    if (layout == NULL || layout->count == 0U) {
        return 0U;
    }

    const mano_text_row_position_t position =
        mano_text_row_at(layout, text, size, ctx->session->state->caret);

    const mano_text_row_t *line = &layout->items[position.row];

    if (position.column < line->size) {
        const size_t next =
            mano_utf8_next(line->text, line->size, position.column);

        return mano_text_offset_at(layout, text, size,
                                   (mano_text_row_position_t){
                                       .row = position.row,
                                       .column = next,
                                   });
    }

    if (position.row + 1U < layout->count) {
        return mano_text_offset_at(layout, text, size,
                                   (mano_text_row_position_t){
                                       .row = position.row + 1U,
                                       .column = 0U,
                                   });
    }

    return size;
}

static size_t home_row_offset(const mano_key_context_t *ctx) {
    const mano_text_layout_t *layout =
        mano_text_area_editor_layout(ctx->editor);

    const char *text = ctx->session->text->data;
    const size_t size = ctx->session->text->size;

    if (layout == NULL || layout->count == 0U) {
        return 0U;
    }

    const size_t row =
        mano_text_row_at(layout, text, size, ctx->session->state->caret).row;

    return mano_text_offset_at(
        layout, text, size,
        (mano_text_row_position_t){.row = row, .column = 0U});
}

static size_t end_row_offset(const mano_key_context_t *ctx) {
    const mano_text_layout_t *layout =
        mano_text_area_editor_layout(ctx->editor);

    const char *text = ctx->session->text->data;
    const size_t size = ctx->session->text->size;

    if (layout == NULL || layout->count == 0U) {
        return 0U;
    }

    const size_t row =
        mano_text_row_at(layout, text, size, ctx->session->state->caret).row;

    return mano_text_offset_at(layout, text, size,
                               (mano_text_row_position_t){
                                   .row = row,
                                   .column = layout->items[row].size,
                               });
}

static void move_caret_vertically(const mano_key_context_t *ctx, bool up,
                                  bool extend) {
    const mano_text_layout_t *layout =
        mano_text_area_editor_layout(ctx->editor);

    const char *text = ctx->session->text->data;
    const size_t size = ctx->session->text->size;

    if (layout == NULL || layout->count == 0U) {
        return;
    }

    const mano_text_row_position_t position =
        mano_text_row_at(layout, text, size, ctx->session->state->caret);

    size_t target_row = position.row;

    if (up && position.row > 0U) {
        target_row = position.row - 1U;
    } else if (!up && position.row + 1U < layout->count) {
        target_row = position.row + 1U;
    }

    if (target_row == position.row) {
        return;
    }

    const mano_text_row_t *line = &layout->items[position.row];

    const float column = mano_text_engine_caret_offset(
        mano_surface_painter_text(ctx->painter), line->text, line->size,
        &ctx->session->style, position.column);

    const mano_text_row_t *target_line = &layout->items[target_row];

    const size_t target_column = mano_text_engine_caret_index(
        mano_surface_painter_text(ctx->painter), target_line->text,
        target_line->size, &ctx->session->style, column);

    mano_text_area_editor_move_to(
        ctx->editor,
        mano_text_offset_at(layout, text, size,
                            (mano_text_row_position_t){
                                .row = target_row,
                                .column = target_column,
                            }),
        extend);
}

static void key_backspace(const mano_key_context_t *ctx) {
    if (mano_text_area_editor_erase_selection(ctx->editor)) {
        return;
    }

    mano_widget_state_t *state = ctx->session->state;

    if (state->caret == 0U) {
        return;
    }

    mano_text_area_editor_record(ctx->editor);

    if (mano_text_edit_buffer_erase_backward(ctx->session->text, state)) {
        ctx->session->result.changed = true;
        ctx->session->moved = true;
    }
}

static void key_delete(const mano_key_context_t *ctx) {
    if (mano_text_area_editor_erase_selection(ctx->editor)) {
        return;
    }

    mano_widget_state_t *state = ctx->session->state;

    if (state->caret >= ctx->session->text->size) {
        return;
    }

    mano_text_area_editor_record(ctx->editor);

    if (mano_text_edit_buffer_erase_forward(ctx->session->text, state)) {
        ctx->session->result.changed = true;
        ctx->session->moved = true;
    }
}

static void insert_typed_text(const mano_key_context_t *ctx,
                              const char *incoming, size_t incoming_size) {
    if (mano_text_area_editor_insert(ctx->editor, incoming, incoming_size) !=
        MANO_OK) {
        return;
    }

    ctx->session->result.changed = true;
    ctx->session->moved = true;
}

static void key_select_all(const mano_key_context_t *ctx) {
    mano_text_edit_buffer_select_all(ctx->session->text->data,
                                     ctx->session->text->size,
                                     ctx->session->state);

    ctx->session->moved = true;
}

static void key_copy_or_cut(const mano_key_context_t *ctx, bool cut) {
    if (mano_text_edit_buffer_copy_selection(
            ctx->session->text->data, ctx->session->text->size,
            ctx->session->state->caret,
            ctx->session->state->anchor) != MANO_OK) {
        return;
    }

    if (cut) {
        (void)mano_text_area_editor_erase_selection(ctx->editor);
    }
}

static void key_paste(const mano_key_context_t *ctx) {
    const mano_text_result_t clipboard = mano_text_edit_buffer_clipboard_text();

    if (clipboard.status != MANO_OK || clipboard.text == NULL) {
        free(clipboard.text);
        return;
    }

    const mano_text_result_t cleaned =
        mano_strip_carriage_returns(clipboard.text, strlen(clipboard.text));

    if (cleaned.status == MANO_OK && cleaned.text != NULL) {
        insert_typed_text(ctx, cleaned.text, strlen(cleaned.text));
    }

    free(cleaned.text);
    free(clipboard.text);
}

static void key_undo(const mano_key_context_t *ctx) {
    if (!mano_text_area_editor_history_synced(ctx->editor) ||
        ctx->session->state->undo.count == 0U) {
        return;
    }

    mano_text_area_editor_replay(ctx->editor, true);
}

static void key_redo(const mano_key_context_t *ctx) {
    if (!mano_text_area_editor_history_synced(ctx->editor) ||
        ctx->session->state->redo.count == 0U) {
        return;
    }

    mano_text_area_editor_replay(ctx->editor, false);
}

static void move_for_key(const mano_key_context_t *ctx,
                         const mano_key_event_t *key) {
    const bool extend = (key->modifiers & SDL_KMOD_SHIFT) != 0U;
    const bool control = (key->modifiers & SDL_KMOD_CTRL) != 0U;

    switch (key->keycode) {
    case SDLK_LEFT:
        mano_text_area_editor_move_to(ctx->editor,
                                      control ? left_control_offset(ctx)
                                              : left_caret_offset(ctx),
                                      extend);

        break;
    case SDLK_RIGHT:
        mano_text_area_editor_move_to(ctx->editor,
                                      control ? right_control_offset(ctx)
                                              : right_caret_offset(ctx),
                                      extend);

        break;
    case SDLK_HOME:
        mano_text_area_editor_move_to(
            ctx->editor, control ? 0U : home_row_offset(ctx), extend);

        break;
    case SDLK_END:
        mano_text_area_editor_move_to(
            ctx->editor,
            control ? ctx->session->text->size : end_row_offset(ctx), extend);

        break;
    default:
        break;
    }
}

static void apply_command(const mano_key_context_t *ctx,
                          const mano_key_event_t *key) {
    switch (mano_edit_command_of(*key)) {
    case MANO_EDIT_COMMAND_SELECT_ALL:
        key_select_all(ctx);
        break;
    case MANO_EDIT_COMMAND_COPY:
        key_copy_or_cut(ctx, false);
        break;
    case MANO_EDIT_COMMAND_CUT:
        key_copy_or_cut(ctx, true);
        break;
    case MANO_EDIT_COMMAND_PASTE:
        key_paste(ctx);
        break;
    case MANO_EDIT_COMMAND_UNDO:
        key_undo(ctx);
        break;
    case MANO_EDIT_COMMAND_REDO:
        key_redo(ctx);
        break;
    default:
        break;
    }
}

void mano_text_area_key_handler_run(mano_text_area_editor_t *editor,
                                    mano_frame_t *frame,
                                    mano_surface_painter_t *painter,
                                    mano_text_area_session_t *session) {
    if (editor == NULL || frame == NULL || session == NULL ||
        !session->focused) {
        return;
    }

    session->result.focused = true;

    mano_key_context_t ctx = {
        .editor = editor,
        .frame = frame,
        .painter = painter,
        .session = session,
    };

    mano_keyboard_input_t *keys = mano_frame_keys(frame);
    size_t composition_size = 0U;
    (void)mano_keyboard_input_composition(keys, &composition_size);

    if (composition_size == 0U) {
        size_t count = 0U;
        const mano_key_event_t *events = mano_keyboard_input_keys(keys, &count);

        for (size_t index = 0U; index < count; ++index) {
            const mano_key_event_t *key = &events[index];
            const bool extend = (key->modifiers & SDL_KMOD_SHIFT) != 0U;

            switch (key->keycode) {
            case SDLK_BACKSPACE:
                key_backspace(&ctx);
                break;
            case SDLK_DELETE:
                key_delete(&ctx);
                break;
            case SDLK_LEFT:
            case SDLK_RIGHT:
            case SDLK_HOME:
            case SDLK_END:
                move_for_key(&ctx, key);
                break;
            case SDLK_UP:
            case SDLK_DOWN:
                move_caret_vertically(&ctx, key->keycode == SDLK_UP, extend);
                break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                insert_typed_text(&ctx, "\n", 1U);
                break;
            default:
                apply_command(&ctx, key);
                break;
            }
        }
    }

    // A finished string is applied even while a composition stays open: the
    // platform reports only committed text here, so refusing it for the
    // duration of the composition would lose a candidate confirmed in the
    // same frame the next one began.
    size_t input_size = 0U;
    const char *input = mano_keyboard_input_text_input(keys, &input_size);

    if (input_size > 0U) {
        const mano_text_result_t cleaned =
            mano_strip_carriage_returns(input, input_size);

        mano_keyboard_input_clear_text_input(keys);

        if (cleaned.status == MANO_OK && cleaned.text != NULL) {
            insert_typed_text(&ctx, cleaned.text, strlen(cleaned.text));
        }

        free(cleaned.text);
    }
}
