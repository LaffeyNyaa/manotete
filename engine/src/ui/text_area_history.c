#include "manotete/engine/ui/text_area_history.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/text_edit_buffer.h"
#include "manotete/engine/ui/widget_common.h"

static const size_t UNDO_LIMIT = 50U;

struct mano_text_area_history {
    mano_text_area_session_t *session;
};

static void release_snapshots(mano_text_edit_snapshots_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index].text);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static bool push_snapshot(mano_text_edit_snapshots_t *list, const char *text,
                          size_t size, size_t caret, size_t anchor,
                          size_t limit) {
    if (list->count >= limit) {
        free(list->items[0].text);

        if (list->count > 1U) {
            memmove(list->items, list->items + 1U,
                    (list->count - 1U) * sizeof(mano_text_edit_snapshot_t));
        }

        list->count -= 1U;
    }

    if (list->count >= list->capacity) {
        const size_t grown = list->capacity == 0U ? 8U : list->capacity * 2U;

        mano_text_edit_snapshot_t *items = (mano_text_edit_snapshot_t *)realloc(
            list->items, grown * sizeof(mano_text_edit_snapshot_t));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = grown;
    }

    char *copy = (char *)malloc(size + 1U);

    if (copy == NULL) {
        return false;
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';

    list->items[list->count].text = copy;
    list->items[list->count].size = size;
    list->items[list->count].capacity = size + 1U;
    list->items[list->count].caret = caret;
    list->items[list->count].anchor = anchor;
    list->count += 1U;

    return true;
}

static bool pop_snapshot(mano_text_edit_snapshots_t *list,
                         mano_text_edit_snapshot_t *out) {
    if (list->count == 0U) {
        return false;
    }

    list->count -= 1U;
    *out = list->items[list->count];
    return true;
}

static bool buffer_copy(const mano_text_buffer_t *source,
                        mano_text_buffer_t *out) {
    out->data = NULL;
    out->size = 0U;
    out->capacity = 0U;

    if (source->data == NULL) {
        return true;
    }

    const size_t size = source->size;
    char *copy = (char *)malloc(size + 1U);

    if (copy == NULL) {
        return false;
    }

    memcpy(copy, source->data, size);
    copy[size] = '\0';
    out->data = copy;
    out->size = size;
    out->capacity = size + 1U;

    return true;
}

static bool buffer_assign(mano_text_buffer_t *dest,
                          const mano_text_buffer_t *source) {
    if (source->data == NULL) {
        free(dest->data);
        dest->data = NULL;
        dest->size = 0U;
        dest->capacity = 0U;
        return true;
    }

    if (source->size + 1U > dest->capacity) {
        const size_t size = source->size + 1U;
        char *block = (char *)realloc(dest->data, size);

        if (block == NULL) {
            return false;
        }

        dest->data = block;
        dest->capacity = size;
    }

    memcpy(dest->data, source->data, source->size + 1U);
    dest->size = source->size;
    return true;
}

void mano_text_area_history_refresh_text(mano_widget_state_t *state,
                                         const mano_text_buffer_t *text) {
    const char *source = text->data != NULL ? text->data : "";
    const size_t size = text->size;

    if (size + 1U > state->history_text_capacity) {
        char *block = (char *)realloc(state->history_text, size + 1U);

        if (block == NULL) {
            return;
        }

        state->history_text = block;
        state->history_text_capacity = size + 1U;
    }

    memcpy(state->history_text, source, size);
    state->history_text[size] = '\0';
    state->history_text_size = size;
    state->history_text_valid = true;
}

static bool history_text_matches(const mano_widget_state_t *state,
                                 const mano_text_buffer_t *text) {
    if (state->history_text == NULL || text->data == NULL ||
        state->history_text_size != text->size) {
        return state->history_text == NULL && text->data == NULL;
    }

    return memcmp(state->history_text, text->data, text->size) == 0;
}

mano_text_area_history_t *mano_text_area_history_create(void) {
    return (mano_text_area_history_t *)calloc(1U,
                                              sizeof(mano_text_area_history_t));
}

void mano_text_area_history_destroy(mano_text_area_history_t *history) {
    free(history);
}

void mano_text_area_history_bind(mano_text_area_history_t *history,
                                 mano_text_area_session_t *session) {
    if (history != NULL) {
        history->session = session;
    }
}

void mano_text_area_history_record(mano_text_area_history_t *history) {
    if (history == NULL || history->session == NULL) {
        return;
    }

    mano_text_area_session_t *session = history->session;

    if (session->recorded) {
        return;
    }

    session->recorded = true;

    mano_widget_state_t *state = session->state;

    if (state->history_text_valid &&
        !history_text_matches(state, session->text)) {
        release_snapshots(&state->undo);
        release_snapshots(&state->redo);
    }

    (void)push_snapshot(
        &state->undo, session->text->data != NULL ? session->text->data : "",
        session->text->size, state->caret, state->anchor, UNDO_LIMIT);

    release_snapshots(&state->redo);
}

mano_status_t mano_text_area_history_insert(mano_text_area_history_t *history,
                                            const char *incoming,
                                            size_t incoming_size) {
    if (history == NULL || history->session == NULL ||
        (incoming == NULL && incoming_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_text_area_session_t *session = history->session;
    mano_text_buffer_t edited;

    const mano_status_t copied = buffer_copy(session->text, &edited);

    if (copied != MANO_OK) {
        return copied;
    }

    size_t caret = session->state->caret;
    size_t anchor = session->state->anchor;

    const mano_status_t inserted = mano_text_edit_buffer_text_insert(
        &edited, &caret, &anchor, incoming, incoming_size, session->max_length,
        MANO_TEXT_CHARSET_ANY);

    if (inserted != MANO_OK) {
        free(edited.data);
        return inserted;
    }

    mano_text_area_history_record(history);
    (void)buffer_assign(session->text, &edited);
    session->state->caret = caret;
    session->state->anchor = anchor;
    free(edited.data);

    return MANO_OK;
}

bool mano_text_area_history_erase_selection(mano_text_area_history_t *history) {
    if (history == NULL || history->session == NULL) {
        return false;
    }

    mano_text_area_session_t *session = history->session;

    if (session->state->caret == session->state->anchor) {
        return false;
    }

    mano_text_area_history_record(history);

    if (mano_text_edit_buffer_erase_selected_text(
            session->text, &session->state->caret, &session->state->anchor)) {
        session->result.changed = true;
        session->moved = true;
        return true;
    }

    return false;
}

void mano_text_area_history_replay(mano_text_area_history_t *history,
                                   bool forward) {
    if (history == NULL || history->session == NULL) {
        return;
    }

    mano_text_area_session_t *session = history->session;
    mano_widget_state_t *state = session->state;
    mano_text_edit_snapshots_t *from = forward ? &state->undo : &state->redo;
    mano_text_edit_snapshots_t *to = forward ? &state->redo : &state->undo;

    (void)push_snapshot(
        to, session->text->data != NULL ? session->text->data : "",
        session->text->size, state->caret, state->anchor, UNDO_LIMIT);

    mano_text_edit_snapshot_t snapshot;

    if (!pop_snapshot(from, &snapshot)) {
        return;
    }

    mano_text_buffer_t restored = {
        .data = snapshot.text,
        .size = snapshot.size,
        .capacity = snapshot.capacity,
    };

    (void)buffer_assign(session->text, &restored);
    free(snapshot.text);
    state->caret = snapshot.caret;
    state->anchor = snapshot.anchor;
    session->result.changed = true;
    session->moved = true;
}

bool mano_text_area_history_synced(mano_text_area_history_t *history) {
    if (history == NULL || history->session == NULL) {
        return false;
    }

    mano_text_area_session_t *session = history->session;
    mano_widget_state_t *state = session->state;

    if (state->history_text_valid &&
        history_text_matches(state, session->text)) {
        return true;
    }

    release_snapshots(&state->undo);
    release_snapshots(&state->redo);
    mano_text_area_history_refresh_text(state, session->text);

    return false;
}
