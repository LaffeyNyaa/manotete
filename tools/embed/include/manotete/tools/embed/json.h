#ifndef MANO_TOOLS_EMBED_JSON_H
#define MANO_TOOLS_EMBED_JSON_H

#include <stddef.h>

#include "manotete/tools/embed/json_types.h"

/// A minimal JSON object reader for the locale tables: a flat string-to-text
/// map with insertion order kept, duplicate keys rejected and UTF-8 with or
/// without a BOM accepted.

/// Parse the JSON file at `path` into a flat object. The document takes
/// ownership of nothing at call time: release it with
/// mano_embed_json_document_free regardless of the status.
mano_embed_json_status_t
mano_embed_json_parse_file(const char *path,
                           mano_embed_json_document_t *document);

/// Release the document's entries and buffer.
void mano_embed_json_document_free(mano_embed_json_document_t *document);

#endif // MANO_TOOLS_EMBED_JSON_H
