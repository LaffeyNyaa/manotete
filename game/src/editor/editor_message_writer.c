#include "manotete/game/editor/editor_message_writer.h"

#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"

struct mano_editor_message_writer {
    char *message;
    size_t capacity;
};

mano_editor_message_writer_t *
mano_editor_message_writer_create(char *message, size_t capacity) {
    mano_editor_message_writer_t *writer = malloc(sizeof(*writer));

    if (writer == NULL) {
        return NULL;
    }

    writer->message = message;
    writer->capacity = capacity;

    return writer;
}

void mano_editor_message_writer_destroy(mano_editor_message_writer_t *writer) {
    free(writer);
}

void mano_editor_message_writer_set(mano_editor_message_writer_t *writer,
                                    const char *text, size_t text_size) {
    if (writer == NULL || writer->message == NULL || writer->capacity == 0U ||
        (text == NULL && text_size != 0U)) {
        return;
    }

    const size_t limit = writer->capacity - 1U;

    const size_t count =
        text_size <= limit
            ? text_size
            : mano_utf8_codepoints_before(text, text_size, limit);

    (void)mano_utf8_prefix(text, text_size, count, writer->message,
                           writer->capacity);
}
