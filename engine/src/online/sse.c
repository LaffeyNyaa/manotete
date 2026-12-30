#include "manotete/engine/online/sse.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/sse_types.h"
#include "manotete/engine/online/text_buffer.h"

struct mano_sse_decoder {
    mano_online_text_buffer_t line;
    mano_online_text_buffer_t event;
    mano_online_text_buffer_t data;
    bool has_event;
    bool has_data;
    bool overflowed;
    bool after_carriage_return;
};

void mano_sse_event_destroy(mano_sse_event_t *event) {
    if (event == NULL) {
        return;
    }

    free(event->event);
    free(event->data);
    event->event = NULL;
    event->data = NULL;
}

void mano_sse_events_destroy(mano_sse_events_t *events) {
    if (events == NULL) {
        return;
    }

    for (size_t index = 0U; index < events->count; ++index) {
        mano_sse_event_destroy(&events->items[index]);
    }

    free(events->items);
    events->items = NULL;
    events->count = 0U;
    events->capacity = 0U;
}

static mano_status_t events_reserve(mano_sse_events_t *events) {
    if (events->count < events->capacity) {
        return MANO_OK;
    }

    const size_t capacity =
        events->capacity == 0U ? 16U : events->capacity * 2U;

    if (capacity <= events->capacity ||
        capacity > SIZE_MAX / sizeof(mano_sse_event_t)) {
        return MANO_ERR_RANGE;
    }

    mano_sse_event_t *items =
        realloc(events->items, capacity * sizeof(mano_sse_event_t));

    if (items == NULL) {
        return MANO_ERR_ALLOC;
    }

    events->items = items;
    events->capacity = capacity;
    return MANO_OK;
}

mano_sse_decoder_t *mano_sse_decoder_create(void) {
    return calloc(1U, sizeof(mano_sse_decoder_t));
}

void mano_sse_decoder_destroy(mano_sse_decoder_t *decoder) {
    if (decoder == NULL) {
        return;
    }

    mano_online_text_buffer_destroy(&decoder->line);
    mano_online_text_buffer_destroy(&decoder->event);
    mano_online_text_buffer_destroy(&decoder->data);
    free(decoder);
}

bool mano_sse_decoder_overflowed(const mano_sse_decoder_t *decoder) {
    return decoder != NULL && decoder->overflowed;
}

static bool field_equals(const char *field, size_t size, const char *literal) {
    const size_t literal_size = strlen(literal);

    return size == literal_size &&
           (size == 0U || memcmp(field, literal, size) == 0);
}

static mano_status_t process_field(mano_sse_decoder_t *decoder,
                                   const char *field, size_t field_size) {
    const char *value = field;
    size_t value_size = field_size;
    size_t name_size = field_size;

    for (size_t index = 0U; index < field_size; ++index) {
        if (field[index] == ':') {
            name_size = index;
            value = field + index + 1U;
            value_size = field_size - index - 1U;
            break;
        }
    }

    if (value_size > 0U && value[0] == ' ') {
        value += 1U;
        value_size -= 1U;
    }

    if (field_equals(field, name_size, "event")) {
        mano_text_buffer_clear(&decoder->event);
        decoder->has_event = true;
        return mano_online_text_buffer_add(&decoder->event, value, value_size);
    }

    if (!field_equals(field, name_size, "data")) {
        return MANO_OK;
    }

    const size_t joined = decoder->data.count + (decoder->has_data ? 1U : 0U);

    if (value_size > MANO_SSE_DATA_LIMIT_BYTES ||
        joined > MANO_SSE_DATA_LIMIT_BYTES - value_size) {
        decoder->overflowed = true;
        mano_text_buffer_clear(&decoder->data);
        decoder->has_data = false;
        return MANO_OK;
    }

    if (decoder->has_data) {
        const mano_status_t status =
            mano_online_text_buffer_add_char(&decoder->data, '\n');

        if (status != MANO_OK) {
            return status;
        }
    }

    const mano_status_t status =
        mano_online_text_buffer_add(&decoder->data, value, value_size);

    decoder->has_data = true;
    return status;
}

static mano_status_t finish_line(mano_sse_decoder_t *decoder,
                                 mano_sse_events_t *out_events) {
    if (decoder->line.count > 0U) {
        const mano_status_t status =
            process_field(decoder, decoder->line.data, decoder->line.count);

        mano_text_buffer_clear(&decoder->line);
        return status;
    }

    if (!decoder->has_data && !decoder->has_event) {
        return MANO_OK;
    }

    char *event_text = mano_text_duplicate(
        decoder->event.data == NULL ? "" : decoder->event.data,
        decoder->event.count);

    char *data_text = mano_text_duplicate(
        decoder->data.data == NULL ? "" : decoder->data.data,
        decoder->data.count);

    if (event_text == NULL || data_text == NULL) {
        free(event_text);
        free(data_text);
        return MANO_ERR_ALLOC;
    }

    const mano_status_t status = events_reserve(out_events);

    if (status != MANO_OK) {
        free(event_text);
        free(data_text);
        return status;
    }

    mano_sse_event_t *item = &out_events->items[out_events->count];

    item->event = event_text;
    item->data = data_text;
    out_events->count += 1U;

    mano_text_buffer_clear(&decoder->event);
    mano_text_buffer_clear(&decoder->data);
    decoder->has_event = false;
    decoder->has_data = false;
    return MANO_OK;
}

mano_status_t mano_sse_decoder_feed(mano_sse_decoder_t *decoder,
                                    const char *data, size_t size,
                                    mano_sse_events_t *out_events) {
    if (decoder == NULL || out_events == NULL || (data == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (decoder->overflowed) {
        return MANO_OK;
    }

    for (size_t index = 0U; index < size; ++index) {
        const char byte = data[index];

        if (decoder->after_carriage_return) {
            decoder->after_carriage_return = false;

            if (byte == '\n') {
                continue;
            }
        }

        mano_status_t status = MANO_OK;

        if (byte == '\r') {
            status = finish_line(decoder, out_events);
            decoder->after_carriage_return = true;
        } else if (byte == '\n') {
            status = finish_line(decoder, out_events);
        } else {
            if (decoder->line.count >= MANO_SSE_LINE_LIMIT_BYTES) {
                decoder->overflowed = true;
                mano_text_buffer_clear(&decoder->line);
                return MANO_OK;
            }

            status = mano_online_text_buffer_add_char(&decoder->line, byte);
        }

        if (status != MANO_OK) {
            return status;
        }

        if (decoder->overflowed) {
            return MANO_OK;
        }
    }

    return MANO_OK;
}
