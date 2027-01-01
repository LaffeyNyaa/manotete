#ifndef MANO_GAME_ABOUT_EMBEDDED_DOCUMENTS_H
#define MANO_GAME_ABOUT_EMBEDDED_DOCUMENTS_H

#include <stdbool.h>
#include <stddef.h>

/// The About documents arrive as one raw DEFLATE arena so the binary carries
/// their compressed bytes; the arena inflates on the first text request, which
/// is exactly when the pane first builds a document, and then lives as long as
/// the handle because the pane may re-show any row at any time. The handle owns
/// the inflated arena.
typedef struct mano_about_embedded_documents mano_about_embedded_documents_t;

/// Creates an empty document set; the arena inflates on the first text request.
/// @return The new handle, or NULL when allocation fails.
mano_about_embedded_documents_t *mano_about_embedded_documents_create(void);

/// Releases `documents` and every text it handed out; NULL is a no-op.
void mano_about_embedded_documents_destroy(
    mano_about_embedded_documents_t *documents);

/// The one document set every About row reads from, created on first use.
/// @return The shared handle, or NULL when it cannot be created.
mano_about_embedded_documents_t *mano_about_embedded_documents_instance(void);

/// Whether the build embedded `file`, without forcing the inflate, so the row
/// list can be filtered every frame cheaply.
/// @param file Borrowed document name; caller keeps ownership.
/// @param file_size Byte count of `file`.
/// @return True when the embedded table names `file`.
bool mano_about_embedded_documents_contains(const char *file, size_t file_size);

/// The embedded About text of `file`, the one document the build carried under
/// that name; the compressed arena inflates on the first call, so only opening
/// the About pane pays for it.
/// @param documents Handle from `create` or `instance`.
/// @param file Borrowed document name; caller keeps ownership.
/// @param file_size Byte count of `file`.
/// @param size Receives the byte count of the returned text; set to zero when
/// nothing is returned.
/// @return A pointer into the handle's arena, valid until the handle is
/// destroyed, or NULL when this build ships no such document or the arena
/// cannot inflate, which is also how a platform-filtered row reports its
/// absence.
const char *
mano_about_embedded_documents_text(mano_about_embedded_documents_t *documents,
                                   const char *file, size_t file_size,
                                   size_t *size);

/// The embedded About text of `file` read from the shared instance.
/// @param file Borrowed document name; caller keeps ownership.
/// @param file_size Byte count of `file`.
/// @param size Receives the byte count of the returned text; set to zero when
/// nothing is returned.
/// @return A pointer into the shared arena, valid for the life of the process,
/// or NULL when this build ships no such document.
const char *mano_about_embedded_documents_license_text(const char *file,
                                                       size_t file_size,
                                                       const size_t *size);

#endif // MANO_GAME_ABOUT_EMBEDDED_DOCUMENTS_H
