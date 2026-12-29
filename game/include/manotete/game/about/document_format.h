#ifndef MANO_GAME_ABOUT_DOCUMENT_FORMAT_H
#define MANO_GAME_ABOUT_DOCUMENT_FORMAT_H

#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"

/// Folds an embedded document to the prose the About pane shows, so the stored
/// file is never rewritten: a symbol the interface font cannot draw becomes
/// ASCII, the upstream's hard wraps are rejoined inside each paragraph, and a
/// Markdown document keeps its headings, bullets and quotes as separate blocks.

/// Renders an embedded license text: the upstream's hard wraps are rejoined
/// inside each paragraph and a blank line starts a new one.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param size Byte count of `text`.
/// @return OK and the rendered text, which the caller frees; ERR_INVALID for a
/// NULL text with a non-zero size, or ERR_ALLOC when an intermediate buffer
/// cannot grow.
mano_text_result_t mano_about_document_format_license(const char *text,
                                                      size_t size);

/// Renders this project's Markdown documents: heading, quote, emphasis,
/// code-span and link markers are folded away and bullets keep one line each.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param size Byte count of `text`.
/// @return OK and the rendered text, which the caller frees; ERR_INVALID for a
/// NULL text with a non-zero size, or ERR_ALLOC when an intermediate buffer
/// cannot grow.
mano_text_result_t mano_about_document_format_markdown(const char *text,
                                                       size_t size);

#endif // MANO_GAME_ABOUT_DOCUMENT_FORMAT_H
