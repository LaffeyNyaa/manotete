#ifndef MANO_GAME_ABOUT_DOCUMENT_H
#define MANO_GAME_ABOUT_DOCUMENT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"

/// Renders an embedded license text for the About pane: the upstream's hard
/// wraps are rejoined inside each paragraph, a blank line starts a new one, and
/// symbols the interface font cannot draw are folded to ASCII while drawing, so
/// the stored file is never changed.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param size Byte count of `text`.
/// @return OK and the rendered text, which the caller frees; ERR_INVALID for a
/// NULL text with a non-zero size, or ERR_ALLOC when the formatted text cannot
/// be allocated.
mano_text_result_t mano_about_format_license(const char *text, size_t size);

/// Renders this project's Markdown documents for the About pane: heading,
/// quote, emphasis, code-span and link markers are folded away and bullets keep
/// one line each, so the written offer reads as prose beside the license pages.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param size Byte count of `text`.
/// @return OK and the rendered text, which the caller frees; ERR_INVALID for a
/// NULL text with a non-zero size, or ERR_ALLOC when the formatted text cannot
/// be allocated.
mano_text_result_t mano_about_format_markdown(const char *text, size_t size);

/// Whether the build embedded `file`, without forcing the inflate, so the row
/// list can be filtered every frame cheaply.
/// @param file Borrowed document name; caller keeps ownership.
/// @param file_size Byte count of `file`.
/// @return True when the embedded table names `file`.
bool mano_about_embedded_license_present(const char *file, size_t file_size);

#endif // MANO_GAME_ABOUT_DOCUMENT_H
