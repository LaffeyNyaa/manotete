#ifndef MANO_GAME_EDITOR_EDITOR_MESSAGE_WRITER_H
#define MANO_GAME_EDITOR_EDITOR_MESSAGE_WRITER_H

#include <stddef.h>

/// Writes a status message into a fixed-length character buffer, cutting it on
/// a UTF-8 code-point boundary so the editor's message field never shows a
/// dangling lead byte.
typedef struct mano_editor_message_writer mano_editor_message_writer_t;

/// Creates a writer targeting `message` of `capacity` bytes.
/// @param message Borrowed destination buffer owned by the caller.
/// @param capacity Byte capacity of `message`.
/// @return The writer, or NULL on allocation failure.
mano_editor_message_writer_t *
mano_editor_message_writer_create(char *message, size_t capacity);

/// Releases `writer`; NULL is a no-op.
void mano_editor_message_writer_destroy(mano_editor_message_writer_t *writer);

/// Writes a UTF-8-safe, NUL-terminated prefix of `text` into the buffer.
/// @param writer Writer to use; must not be NULL.
/// @param text Borrowed text to write.
/// @param text_size Byte count of `text`.
void mano_editor_message_writer_set(mano_editor_message_writer_t *writer,
                                    const char *text, size_t text_size);

#endif // MANO_GAME_EDITOR_EDITOR_MESSAGE_WRITER_H
