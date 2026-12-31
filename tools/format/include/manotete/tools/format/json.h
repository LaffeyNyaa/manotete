#ifndef MANO_TOOLS_FORMAT_JSON_H
#define MANO_TOOLS_FORMAT_JSON_H

#include <stdbool.h>

#include "manotete/tools/format/status.h"

/// Validate ``text`` as one JSON document. On ``MANO_ERROR_JSON`` a
/// caller-owned detail message is returned through ``error``, otherwise NULL.
mano_status_t mano_json_validate(const char *text, char **error);

#endif // MANO_TOOLS_FORMAT_JSON_H
