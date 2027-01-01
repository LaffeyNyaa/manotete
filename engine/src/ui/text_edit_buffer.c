#include "manotete/engine/ui/text_edit_buffer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/widget_common.h"

static size_t clamp_size(size_t value, size_t limit) {
    return value > limit ? limit : value;
}

static const char *filter_charset(const char *inserted, size_t inserted_size,
                                  mano_text_charset_t charset, char **owned,
                                  size_t *accepted_size) {
    *owned = NULL;
    *accepted_size = inserted_size;

    if (charset != MANO_TEXT_CHARSET_DIGITS) {
        return inserted;
    }

    char *digits = (char *)malloc(inserted_size + 1U);

    if (digits == NULL) {
        return NULL;
    }

    size_t count = 0U;

    for (size_t index = 0U; index < inserted_size; ++index) {
        if (inserted[index] >= '0' && inserted[index] <= '9') {
            digits[count++] = inserted[index];
        }
    }

    digits[count] = '\0';
    *owned = digits;
    *accepted_size = count;

    return digits;
}

static bool reserve_text(mano_text_buffer_t *text, size_t needed) {
    if (needed <= text->capacity && text->data != NULL) {
        return true;
    }

    size_t grown = text->capacity == 0U ? 16U : text->capacity;

    while (grown < needed) {
        grown *= 2U;
    }

    char *block = (char *)realloc(text->data, grown);

    if (block == NULL) {
        return false;
    }

    text->data = block;
    text->capacity = grown;

    return true;
}

void mano_text_edit_buffer_clamp_text_offsets(const char *text, size_t size,
                                              mano_widget_state_t *state) {
    (void)text;
    state->caret = clamp_size(state->caret, size);
    state->anchor = clamp_size(state->anchor, size);
}

void mano_text_edit_buffer_drop_idle_selection(mano_widget_state_t *state,
                                               bool focused) {
    if (!focused && state->caret != state->anchor) {
        state->anchor = state->caret;
    }
}

mano_status_t mano_text_edit_buffer_text_insert(mano_text_buffer_t *text,
                                                size_t *caret, size_t *anchor,
                                                const char *inserted,
                                                size_t inserted_size,
                                                size_t max_length,
                                                mano_text_charset_t charset) {
    if (text == NULL || caret == NULL || anchor == NULL ||
        (inserted == NULL && inserted_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    char *filtered = NULL;
    size_t accepted_size = 0U;

    const char *accepted = filter_charset(inserted, inserted_size, charset,
                                          &filtered, &accepted_size);

    if (accepted == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (accepted_size == 0U) {
        free(filtered);
        return MANO_ERR_INVALID;
    }

    const size_t size = clamp_size(text->size, text->capacity);
    const size_t low = clamp_size(*caret, size);
    const size_t high = clamp_size(*anchor, size);
    const size_t begin = low < high ? low : high;
    const size_t end = low > high ? low : high;
    const size_t remaining = size - (end - begin);

    if (max_length != 0U && remaining + accepted_size > max_length) {
        free(filtered);
        return MANO_ERR_INVALID;
    }

    const size_t next_size = remaining + accepted_size;

    if (!reserve_text(text, next_size + 1U)) {
        free(filtered);
        return MANO_ERR_ALLOC;
    }

    if (end < size) {
        memmove(text->data + begin + accepted_size, text->data + end,
                size - end + 1U);
    }

    memcpy(text->data + begin, accepted, accepted_size);
    text->data[next_size] = '\0';
    text->size = next_size;
    *caret = begin + accepted_size;
    *anchor = *caret;

    free(filtered);
    return MANO_OK;
}

bool mano_text_edit_buffer_erase_selected_text(mano_text_buffer_t *text,
                                               size_t *caret, size_t *anchor) {
    if (text == NULL || caret == NULL || anchor == NULL || *caret == *anchor) {
        return false;
    }

    const size_t size = clamp_size(text->size, text->capacity);
    const mano_text_selection_t span = mano_selection_span(*caret, *anchor);
    const size_t begin = clamp_size(span.begin, size);
    const size_t end = clamp_size(span.end, size);

    if (begin == end) {
        *caret = begin;
        *anchor = begin;
        return false;
    }

    if (end < size) {
        memmove(text->data + begin, text->data + end, size - end + 1U);
    } else {
        text->data[begin] = '\0';
    }

    text->size = size - (end - begin);
    *caret = begin;
    *anchor = begin;

    return true;
}

bool mano_text_edit_buffer_erase_previous_codepoint(
    mano_text_buffer_t *text, mano_widget_state_t *state) {
    if (text == NULL || state == NULL || state->caret == 0U ||
        text->data == NULL) {
        return false;
    }

    const size_t size = clamp_size(text->size, text->capacity);

    const size_t begin =
        mano_utf8_previous(text->data, size, clamp_size(state->caret, size));

    if (begin == state->caret) {
        return false;
    }

    memmove(text->data + begin, text->data + state->caret,
            size - state->caret + 1U);

    text->size = size - (state->caret - begin);
    state->caret = begin;
    state->anchor = begin;

    return true;
}

bool mano_text_edit_buffer_erase_next_codepoint(mano_text_buffer_t *text,
                                                size_t *caret) {
    if (text == NULL || caret == NULL || text->data == NULL) {
        return false;
    }

    const size_t size = clamp_size(text->size, text->capacity);
    const size_t at = clamp_size(*caret, size);

    if (at >= size) {
        return false;
    }

    const size_t end = mano_utf8_next(text->data, size, at);

    memmove(text->data + at, text->data + end, size - end + 1U);
    text->size = size - (end - at);

    return true;
}

mano_status_t mano_text_edit_buffer_copy_selection(const char *text,
                                                   size_t size, size_t caret,
                                                   size_t anchor) {
    if (text == NULL || caret == anchor) {
        return MANO_ERR_NOT_FOUND;
    }

    const mano_text_selection_t span = mano_selection_span(caret, anchor);
    const size_t begin = clamp_size(span.begin, size);
    const size_t end = clamp_size(span.end, size);

    if (begin == end) {
        return MANO_ERR_NOT_FOUND;
    }

    char *copied = (char *)malloc((end - begin) + 1U);

    if (copied == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(copied, text + begin, end - begin);
    copied[end - begin] = '\0';
    SDL_SetClipboardText(copied);
    free(copied);

    return MANO_OK;
}

mano_text_result_t mano_text_edit_buffer_clipboard_text(void) {
    mano_text_result_t result = {MANO_ERR_NOT_FOUND, NULL};
    char *clipboard = SDL_GetClipboardText();

    if (clipboard == NULL) {
        return result;
    }

    const size_t size = strlen(clipboard);
    char *copy = (char *)malloc(size + 1U);

    if (copy != NULL) {
        memcpy(copy, clipboard, size + 1U);
        result.status = MANO_OK;
        result.text = copy;
    } else {
        result.status = MANO_ERR_ALLOC;
    }

    SDL_free(clipboard);
    return result;
}

void mano_text_edit_buffer_select_all(const char *text, size_t size,
                                      mano_widget_state_t *state) {
    (void)text;
    state->anchor = 0U;
    state->caret = size;
}

bool mano_text_edit_buffer_erase_backward(mano_text_buffer_t *text,
                                          mano_widget_state_t *state) {
    if (mano_text_edit_buffer_erase_selected_text(text, &state->caret,
                                                  &state->anchor)) {
        return true;
    }

    return mano_text_edit_buffer_erase_previous_codepoint(text, state);
}

bool mano_text_edit_buffer_erase_forward(mano_text_buffer_t *text,
                                         mano_widget_state_t *state) {
    if (mano_text_edit_buffer_erase_selected_text(text, &state->caret,
                                                  &state->anchor)) {
        return true;
    }

    return mano_text_edit_buffer_erase_next_codepoint(text, &state->caret);
}
